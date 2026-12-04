"""OpenDash WebGPU backend (rhi/webgpu): turn the SPIR-V target of an axslcc output file into WGSL, in place.

  python axslc_wgsl.py <axslc file> [<axslc file> ...]

An axslcc file (axmol/rhi/axslc-spec.h) is
    'AXSC' u32 file_size | sc_chunk{u16 major, u16 minor, u16 num_targets, u16 reserved} |
    num_targets x {u32 lang, u32 profile, u32 offset} | per target at <offset>:
    'STAG' u32 size | u32 stage | 'DATA' u32 len <code> | 'REFL' u32 len <reflection>   (size = everything after 'STAG' u32)
The SPIR-V target (lang 4) keeps its reflection (bindings: UBOs set 0, textures set 1); its code becomes WGSL text:
  spirv-opt --split-combined-image-sampler (WGSL has no combined texture+sampler; naga rejects OpTypeSampledImage),
  each split sampler moved to binding + 16 (the WebGPU backend's bind group layout: texture N, sampler N + 16), then
  naga (cargo install naga-cli) -> WGSL. The other targets (GLES for the WebGL fallback) are copied unchanged.
Tools: spirv-opt from $VULKAN_SDK/Bin (or PATH), naga from ~/.cargo/bin (or PATH); NAGA / SPIRV_OPT override.
"""
import os, shutil, struct, subprocess, sys, tempfile

SC_LANG_SPIRV = 4   # axslc ShaderLang enum: ESSL 0, HLSL 1, MSL 2, GLSL 3, SPIRV 4
SPIRV_MAGIC = 0x07230203
SAMPLER_BINDING_OFFSET = 16


def tool(env, name, guesses):
    if os.environ.get(env):
        return os.environ[env]
    for g in guesses:
        if g and os.path.exists(g):
            return g
    return shutil.which(name) or name


SPIRV_OPT = tool('SPIRV_OPT', 'spirv-opt', [os.path.join(os.environ.get('VULKAN_SDK', ''), 'Bin', 'spirv-opt.exe'),
                                            os.path.join(os.environ.get('VULKAN_SDK', ''), 'bin', 'spirv-opt')])
NAGA = tool('NAGA', 'naga', [os.path.join(os.path.expanduser('~'), '.cargo', 'bin', 'naga.exe'),
                             os.path.join(os.path.expanduser('~'), '.cargo', 'bin', 'naga')])


def remap_sampler_bindings(spv):
    w = list(struct.unpack('<%dI' % (len(spv) // 4), spv))
    stypes, sptrs, svars = set(), set(), set()
    i = 5
    while i < len(w):
        wc, op = w[i] >> 16, w[i] & 0xffff
        if op == 26:                      # OpTypeSampler
            stypes.add(w[i + 1])
        elif op == 32 and w[i + 3] in stypes:   # OpTypePointer
            sptrs.add(w[i + 1])
        elif op == 59 and w[i + 1] in sptrs:    # OpVariable
            svars.add(w[i + 2])
        i += max(wc, 1)
    i = 5
    while i < len(w):
        wc, op = w[i] >> 16, w[i] & 0xffff
        if op == 71 and wc == 4 and w[i + 2] == 33 and w[i + 1] in svars:   # OpDecorate <var> Binding <n>
            w[i + 3] += SAMPLER_BINDING_OFFSET
        i += max(wc, 1)
    return struct.pack('<%dI' % len(w), *w)


def spirv_to_wgsl(spv, label):
    with tempfile.TemporaryDirectory() as d:
        a, b, c = os.path.join(d, 'a.spv'), os.path.join(d, 'b.spv'), os.path.join(d, 'c.wgsl')
        with open(a, 'wb') as f:
            f.write(spv)
        r = subprocess.run([SPIRV_OPT, '--split-combined-image-sampler', a, '-o', b], capture_output=True, text=True)
        if r.returncode != 0:
            raise RuntimeError(f'{label}: spirv-opt failed: {r.stderr.strip()[:400]}')
        split = open(b, 'rb').read()
        with open(b, 'wb') as f:
            f.write(remap_sampler_bindings(split))
        r = subprocess.run([NAGA, '--keep-coordinate-space', b, c], capture_output=True, text=True)   # (naga's SPIR-V reader otherwise flips y as if for Vulkan clip space)
        if r.returncode != 0 or not os.path.exists(c):
            msg = [l for l in (r.stderr or r.stdout).splitlines() if 'RelaxedPrecision' not in l]
            raise RuntimeError(f'{label}: naga failed: {" | ".join(msg)[:600]}')
        return explicit_lod(open(c, 'rb').read())


def explicit_lod(wgsl):
    """textureSample(t, s, uv) -> textureSampleLevel(t, s, uv, 0.0): WGSL rejects implicit-derivative sampling in
    non-uniform control flow (GLSL allows it - gd_shader's per-pass branches). The WebGPU backend's textures have ONE mip
    level (TextureWGPU.cpp), so level 0 is exactly what textureSample would read."""
    import re
    t = wgsl.decode('utf-8')
    t = re.sub(r'\btextureSample\(([^()]*)\)', r'textureSampleLevel(\1, 0.0)', t)
    t = re.sub(r'\btextureSampleBias\(([^(),]*,[^(),]*,[^(),]*),[^()]*\)', r'textureSampleLevel(\1, 0.0)', t)
    return t.encode('utf-8')


def convert(path):
    data = open(path, 'rb').read()
    if data[:4] != b'AXSC':
        raise RuntimeError(f'{path}: not an axslc file')
    major, minor, ntargets, reserved = struct.unpack_from('<4H', data, 8)
    entries = [struct.unpack_from('<3I', data, 16 + 12 * k) for k in range(ntargets)]
    head_len = 16 + 12 * ntargets
    stages = []
    for lang, profile, off in entries:
        assert data[off:off + 4] == b'STAG', f'{path}: no STAG at {off}'
        size = struct.unpack_from('<I', data, off + 4)[0]
        stag = data[off:off + 8 + size]
        if lang == SC_LANG_SPIRV:
            stage_id = stag[8:12]
            assert stag[12:16] == b'DATA'
            clen = struct.unpack_from('<I', stag, 16)[0]
            code = stag[20:20 + clen]
            rest = stag[20 + clen:]   # REFL chunk (and anything after)
            if len(code) >= 4 and struct.unpack_from('<I', code, 0)[0] == SPIRV_MAGIC:
                wgsl = spirv_to_wgsl(code, os.path.basename(path)) + b'\0'
                body = stage_id + b'DATA' + struct.pack('<I', len(wgsl)) + wgsl + rest
                stag = b'STAG' + struct.pack('<I', len(body)) + body
        stages.append((lang, profile, stag))
    out = bytearray()
    off = head_len
    ent = b''
    for lang, profile, stag in stages:
        ent += struct.pack('<3I', lang, profile, off)
        off += len(stag)
    out += b'AXSC' + struct.pack('<I', off) + struct.pack('<4H', major, minor, ntargets, reserved) + ent
    for _, _, stag in stages:
        out += stag
    assert len(out) == off
    open(path, 'wb').write(bytes(out))


def main():
    # (a missing converter is fatal: every WebGPU shader would stay SPIR-V, which no browser takes - the page then draws
    # nothing but black while the WebGL fallback still works. A build without naga did exactly that.)
    for name, path in (('naga (cargo install naga-cli --version 30.0.1)', NAGA), ('spirv-opt', SPIRV_OPT)):
        if not (os.path.exists(path) or shutil.which(path)):
            print(f'axslc_wgsl: {name} not found ({path}) - the WebGPU shaders cannot be made', file=sys.stderr)
            return 1
    bad = 0
    for p in sys.argv[1:]:
        try:
            convert(p)
        except Exception as e:   # (a 3D-only shader naga cannot express: keep the file, the WebGPU backend never loads it)
            print(f'axslc_wgsl: {e}', file=sys.stderr)
            bad += 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
