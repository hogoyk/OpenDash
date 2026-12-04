#pragma once
#include <string_view>
// GD save data as the account sync receives it (GManager::loadFromCompressedString :46577): URL-safe base64, gzip/zlib inflate,
// DS_Dictionary plist. Network data: inflated size and nesting depth are capped, malformed input yields an empty result.
#include <cstdint>
#include <cstdio>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include <zlib.h>
#include "axmol/base/Utils.h"
#include "pugixml/pugixml.hpp"

namespace GameToolbox
{
	// one DS_Dictionary value: <s>/<i>/<r> text, <t/> true (absent = false), or a nested <d> dict
	struct GDNode
	{
		enum class Kind { String, Int, Real, True, False, Dict } kind = Kind::String;
		std::string text;
		std::map<std::string, GDNode> dict;

		const GDNode* get(const std::string& key) const
		{
			auto it = dict.find(key);
			return it == dict.end() ? nullptr : &it->second;
		}
		int asInt(int def = 0) const
		{
			if (kind == Kind::True) return 1;
			if (kind == Kind::False) return 0;
			try { return text.empty() ? def : std::stoi(text); } catch (...) { return def; }
		}
		float asFloat(float def = 0.f) const
		{
			try { return text.empty() ? def : std::stof(text); } catch (...) { return def; }
		}
		bool asBool() const { return kind == Kind::True || (kind != Kind::False && asInt(0) != 0); }
	};

	// ZipUtils::decompressString(str, false, 11): URL-safe base64 (padding optional) -> inflate (gzip or zlib header)
	inline bool gdDecompress(const std::string& in, std::string& out, size_t maxOut = 512u * 1024u * 1024u)
	{
		out.clear();
		std::string b64 = in;
		for (char& c : b64)
		{
			if (c == '-') c = '+';
			else if (c == '_') c = '/';
		}
		while (!b64.empty() && (b64.back() == '\0' || b64.back() == '\n' || b64.back() == '\r' || b64.back() == ' '))
			b64.pop_back();
		while (b64.size() % 4) b64.push_back('=');
		auto raw = ax::utils::base64Decode(b64);
		if (raw.empty()) return false;

		z_stream zs{};
		if (inflateInit2(&zs, MAX_WBITS + 32) != Z_OK) return false;
		zs.next_in = reinterpret_cast<Bytef*>(raw.data());
		zs.avail_in = static_cast<uInt>(raw.size());
		std::vector<char> chunk(1u << 20);
		int ret = Z_OK;
		while (ret == Z_OK)
		{
			zs.next_out = reinterpret_cast<Bytef*>(chunk.data());
			zs.avail_out = static_cast<uInt>(chunk.size());
			ret = inflate(&zs, Z_NO_FLUSH);
			if (ret != Z_OK && ret != Z_STREAM_END) break;
			out.append(chunk.data(), chunk.size() - zs.avail_out);
			if (out.size() > maxOut) { ret = Z_MEM_ERROR; break; }   // decompression bomb / garbage
		}
		inflateEnd(&zs);
		if (ret != Z_STREAM_END) { out.clear(); return false; }
		return true;
	}

	// ZipUtils::compressString (libcocos2d 2.2091 0xa7560): gzip deflate (windowBits 31, memLevel 8), then URL-safe padded
	// base64; levels and saves pass level -1. The gzip header's OS byte is zlib's OS_CODE, as in GD.
	inline bool gdCompress(const std::string& in, std::string& out, int level = -1)
	{
		out.clear();
		z_stream zs{};
		if (deflateInit2(&zs, level, Z_DEFLATED, MAX_WBITS + 16, 8, Z_DEFAULT_STRATEGY) != Z_OK) return false;
		std::vector<unsigned char> buf(deflateBound(&zs, static_cast<uLong>(in.size())) + 64);
		zs.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(in.data()));
		zs.avail_in = static_cast<uInt>(in.size());
		zs.next_out = buf.data();
		zs.avail_out = static_cast<uInt>(buf.size());
		const int ret = deflate(&zs, Z_FINISH);
		const size_t n = buf.size() - zs.avail_out;
		deflateEnd(&zs);
		if (ret != Z_STREAM_END) return false;
		out = ax::utils::base64Encode(buf.data(), static_cast<unsigned int>(n));
		for (char& c : out)
		{
			if (c == '+') c = '-';
			else if (c == '/') c = '_';
		}
		return true;
	}

	namespace gdsave_detail
	{
		inline bool parseDict(const pugi::xml_node& d, GDNode& out, int depth)
		{
			if (depth > 64) return false;
			out.kind = GDNode::Kind::Dict;
			std::string key;
			bool haveKey = false;
			for (pugi::xml_node n = d.first_child(); n; n = n.next_sibling())
			{
				const std::string tag{n.name()};
				if (tag == "k" || tag == "key")
				{
					key = std::string{n.child_value()};
					haveKey = true;
					continue;
				}
				if (!haveKey) continue;
				GDNode v;
				if (tag == "d" || tag == "dict")
				{
					if (!parseDict(n, v, depth + 1)) return false;
				}
				else if (tag == "s" || tag == "string") { v.kind = GDNode::Kind::String; v.text = std::string{n.child_value()}; }
				else if (tag == "i" || tag == "integer") { v.kind = GDNode::Kind::Int; v.text = std::string{n.child_value()}; }
				else if (tag == "r" || tag == "real") { v.kind = GDNode::Kind::Real; v.text = std::string{n.child_value()}; }
				else if (tag == "t" || tag == "true") v.kind = GDNode::Kind::True;
				else if (tag == "f" || tag == "false") v.kind = GDNode::Kind::False;
				else { haveKey = false; continue; }
				out.dict[key] = std::move(v);
				haveKey = false;
			}
			return true;
		}
	}

	// DS_Dictionary::loadRootSubDictFromString: <plist ...><dict>|<d> ... </plist> -> the root dict
	inline bool gdParsePlist(const std::string& xml, GDNode& root)
	{
		pugi::xml_document doc;
		if (!doc.load_buffer(xml.data(), xml.size())) return false;
		pugi::xml_node plist = doc.child("plist");
		if (!plist) return false;
		pugi::xml_node d = plist.child("dict");
		if (!d) d = plist.child("d");
		if (!d) return false;
		return gdsave_detail::parseDict(d, root, 0);
	}

	// DS_Dictionary's writer side (libcocos2d; IDA 2.206 :905149), pugixml as in GD: setInteger / setBool / setString write only a
	// non-zero / true / non-empty value, setFloat always. Keys are appended in call order (not GD's alphabetical insert).
	class DSWriter
	{
	public:
		DSWriter()
		{
			_plist = _doc.append_child("plist");
			_plist.append_attribute("version") = "1.0";
			_stack.push_back(_plist.append_child("dict"));
		}
		void setIntegerForKey(const char* key, int v)
		{
			if (!v) return;
			value(key, "i").text().set(std::to_string(v).c_str());
		}
		void setBoolForKey(const char* key, bool v)
		{
			if (v) value(key, "t");
		}
		void setFloatForKey(const char* key, float v)
		{
			char buf[64];
			snprintf(buf, sizeof(buf), "%g", static_cast<double>(v));
			value(key, "r").text().set(buf);
		}
		void setStringForKey(const char* key, const std::string& v)
		{
			if (v.empty()) return;
			value(key, "s").text().set(v.c_str());
		}
		// setSubDictForKey / stepOutOfSubDict
		void setSubDictForKey(const char* key) { _stack.push_back(value(key, "d")); }
		void stepOutOfSubDict() { if (_stack.size() > 1) _stack.pop_back(); }
		// setArrayForKey(key, array): encode(writer, i) writes object i's keys (its encodeWithCoder)
		template <class F> void setArrayForKey(const char* key, size_t count, F&& encode)
		{
			setSubDictForKey(key);
			setBoolForKey("_isArr", true);
			for (size_t i = 0; i < count; i++)
			{
				setSubDictForKey(("k_" + std::to_string(i)).c_str());
				encode(*this, i);
				stepOutOfSubDict();
			}
			stepOutOfSubDict();
		}
		// DS_Dictionary::removeKey: the key and its value out of the current dict
		void removeKey(const char* key)
		{
			pugi::xml_node d = _stack.back();
			for (pugi::xml_node k = d.child("k"); k; k = k.next_sibling("k"))
				if (std::string_view(k.text().get()) == key)
				{
					d.remove_child(k.next_sibling());
					d.remove_child(k);
					return;
				}
		}
		// saveRootSubDictToString: gjver="2.0" on the plist, save_string(indent "\t", format_raw)
		std::string saveRootSubDictToString()
		{
			if (!_plist.attribute("gjver")) _plist.append_attribute("gjver") = "2.0";
			struct W : pugi::xml_writer
			{
				std::string out;
				void write(const void* data, size_t size) override { out.append(static_cast<const char*>(data), size); }
			} w;
			_doc.save(w, "\t", pugi::format_raw);
			return std::move(w.out);
		}

	private:
		pugi::xml_node value(const char* key, const char* tag)
		{
			pugi::xml_node d = _stack.back();
			d.append_child("k").text().set(key);
			return d.append_child(tag);
		}
		pugi::xml_document _doc;
		pugi::xml_node _plist;
		std::vector<pugi::xml_node> _stack;
	};

	// a decoded dict written back (DS_Dictionary::setDictForKey's entries: CCStrings, numbers, sub-dicts; arrays are
	// sub-dicts with _isArr). GDNode keeps no order: entries come out sorted by key, arrays in k_0, k_1, ... order.
	inline void gdWriteDict(DSWriter& w, const GDNode& d)
	{
		auto one = [&w](const std::string& k, const GDNode& v) {
			switch (v.kind)
			{
			case GDNode::Kind::Dict: w.setSubDictForKey(k.c_str()); gdWriteDict(w, v); w.stepOutOfSubDict(); break;
			case GDNode::Kind::Int: w.setIntegerForKey(k.c_str(), v.asInt()); break;
			case GDNode::Kind::Real: w.setFloatForKey(k.c_str(), v.asFloat()); break;
			case GDNode::Kind::True: w.setBoolForKey(k.c_str(), true); break;
			case GDNode::Kind::False: break;
			default: w.setStringForKey(k.c_str(), v.text); break;
			}
		};
		if (const GDNode* a = d.get("_isArr"); a && a->asBool())
		{
			w.setBoolForKey("_isArr", true);
			for (size_t i = 0;; i++)
			{
				const std::string k = "k_" + std::to_string(i);
				const GDNode* n = d.get(k);
				if (!n) break;
				one(k, *n);
			}
			return;
		}
		for (auto& [k, v] : d.dict) one(k, v);
	}

	// DS_Dictionary::saveRootSubDictToCompressedFile's payload (libcocos2d 2.2091 0x1d4f0): compressString(xml,
	// encrypt = true, level 1, key 11) - gzip level 1, base64 (url-safe), every character XOR 11
	inline bool gdEncodeSaveFile(const std::string& xml, std::string& out)
	{
		if (!gdCompress(xml, out, 1)) return false;
		for (char& c : out) c = static_cast<char>(c ^ 11);
		return true;
	}

	// loadRootSubDictFromCompressedFile's payload -> the plist: XOR 11 + decompress, or a plain XML file as is
	inline bool gdDecodeSaveFile(const std::string& data, std::string& xml)
	{
		size_t i = 0;
		while (i < data.size() && (data[i] == ' ' || data[i] == '\n' || data[i] == '\r' || data[i] == '\t')) i++;
		if (i < data.size() && data[i] == '<') { xml = data.substr(i); return true; }
		std::string b64 = data;
		for (char& c : b64) c = static_cast<char>(c ^ 11);
		return gdDecompress(b64, xml);
	}

	// an _isArr sub-dict's entries in index order (k_0, k_1, ...; GDNode's map would sort k_10 before k_2)
	inline std::vector<const GDNode*> gdArrayItems(const GDNode* arr)
	{
		std::vector<const GDNode*> out;
		if (!arr || arr->kind != GDNode::Kind::Dict) return out;
		for (size_t i = 0;; i++)
		{
			const GDNode* n = arr->get("k_" + std::to_string(i));
			if (!n) break;
			out.push_back(n);
		}
		return out;
	}
}
