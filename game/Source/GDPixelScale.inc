// GameObject::setupPixelScale (2.2081 PC 0x1c3300), generated from the Ghidra pseudocode: pixel-art object scale
// (+0x528 / +0x52c) by id and the default z order step it adds (+0x420).
// clang-format off
static void gdSetupPixelScale(int gdId, float& sx, float& sy, int& zDelta)

{
  int iVar1;
  uint32_t uVar2;
  float fVar3;
  uint32_t uVar4;
  float fVar5;
  
  iVar1 = gdId;
  if (iVar1 < 0x8fa) {
    if (iVar1 == 0x8f9) {
switchD_1401c3349_caseD_81e:
      fVar3 = 15.0;
      goto LAB_1401c3848;
    }
    switch(iVar1) {
    case 0x816:
    case 0x817:
    case 0x818:
    case 0x819:
    case 0x81a:
    case 0x81b:
    case 0x81c:
    case 0x81d:
    case 0x823:
    case 0x824:
    case 0x825:
    case 0x826:
    case 0x827:
    case 0x828:
    case 0x82a:
    case 0x82b:
    case 0x82e:
    case 0x82f:
    case 0x830:
    case 0x848:
    case 0x849:
    case 0x8a6:
    case 0x8a7:
    case 0x8a8:
    case 0x8a9:
    case 0x8aa:
    case 0x8ab:
switchD_1401c3349_caseD_816:
      fVar3 = 11.0;
      break;
    case 0x81e:
    case 0x81f:
    case 0x820:
    case 0x821:
    case 0x822:
    case 0x82d:
    case 0x837:
    case 0x83e:
    case 0x84a:
    case 0x84b:
    case 0x84c:
    case 0x84d:
    case 0x860:
    case 0x861:
    case 0x862:
    case 0x863:
    case 0x864:
    case 0x868:
    case 0x869:
    case 0x891:
    case 0x892:
    case 0x893:
    case 0x894:
    case 0x895:
    case 0x896:
    case 0x897:
    case 0x898:
    case 0x899:
    case 0x8a1:
    case 0x8ac:
    case 0x8c9:
    case 0x8ca:
      goto switchD_1401c3349_caseD_81e;
    case 0x829:
    case 0x82c:
    case 0x831:
switchD_1401c3349_caseD_829:
      fVar3 = 30.02;
      fVar5 = fVar3;
      goto LAB_1401c3857;
    default:
switchD_1401c3349_caseD_832:
      fVar3 = 16.0;
      break;
    case 0x835:
    case 0x86a:
    case 0x86b:
      fVar3 = 17.0;
      break;
    case 0x839:
    case 0x83a:
    case 0x83b:
    case 0x850:
    case 0x851:
    case 0x852:
    case 0x853:
    case 0x854:
      goto switchD_1401c3349_caseD_839;
    case 0x83d:
    case 0x8cf:
switchD_1401c3349_caseD_83d:
      fVar3 = 14.0;
      break;
    case 0x857:
    case 0x858:
switchD_1401c3349_caseD_857:
      fVar3 = 13.0;
      break;
    case 0x859:
    case 0x85a:
    case 0x85b:
switchD_1401c3349_caseD_859:
      fVar3 = 10.0;
      break;
    case 0x86c:
    case 0x86d:
    case 0x86e:
    case 0x86f:
    case 0x870:
    case 0x871:
    case 0x872:
    case 0x873:
    case 0x874:
switchD_1401c3349_caseD_86c:
      fVar3 = 9.0;
      break;
    case 0x889:
    case 0x88a:
    case 0x88b:
    case 0x88c:
    case 0x88d:
    case 0x88e:
      fVar3 = 7.0;
      break;
    case 0x89a:
    case 0x89b:
    case 0x89c:
    case 0x89d:
      fVar3 = 8.0;
    }
LAB_1401c3848:
    fVar3 = 30.0 / fVar3;
    fVar5 = fVar3;
LAB_1401c3857:
    sx = fVar3;
    sy = fVar5;
    if (iVar1 < 0x9a3) {
      if (iVar1 != 0x9a2) {
        switch(iVar1) {
        case 0x822:
        case 0x828:
        case 0x848:
        case 0x849:
        case 0x852:
        case 0x853:
        case 0x854:
        case 0x855:
        case 0x856:
        case 0x857:
        case 0x858:
        case 0x85a:
        case 0x85b:
        case 0x85c:
        case 0x85d:
        case 0x86b:
        case 0x8b6:
        case 0x8b7:
        case 0x8b8:
        case 0x8b9:
        case 0x8ba:
        case 0x8bb:
        case 0x8bc:
        case 0x8bd:
        case 0x8be:
        case 0x8e7:
          goto switchD_1401c38a6_caseD_822;
        default:
          return;
        case 0x829:
        case 0x82c:
        case 0x831:
          break;
        case 0x8e8:
          zDelta += 2;
          return;
        }
      }
switchD_1401c38a6_caseD_829:
      zDelta += -1;
      return;
    }
LAB_1401c3623:
    if (0x1110 < iVar1) {
      switch(iVar1) {
      case 0x1111:
      case 0x1112:
      case 0x1113:
      case 0x1114:
      case 0x1115:
      case 0x1116:
      case 0x1117:
      case 0x1118:
      case 0x1119:
      case 0x111a:
      case 0x111b:
      case 0x111c:
      case 0x111d:
      case 0x111e:
      case 0x111f:
        goto switchD_1401c38a6_caseD_822;
      default:
        return;
      }
    }
    if (iVar1 == 0x1110) goto switchD_1401c38a6_caseD_822;
    goto code_r0x0001401c3644;
  }
  if (iVar1 < 0xa3c) {
    if (iVar1 != 0xa3b) {
      switch(iVar1) {
      case 0x8fa:
      case 0x8fb:
      case 0x8fc:
      case 0x8fd:
      case 0x8fe:
      case 0x8ff:
      case 0x900:
      case 0x901:
      case 0x902:
      case 0x907:
      case 0x908:
      case 0x909:
      case 0x90a:
      case 0x931:
      case 0x932:
      case 0x933:
      case 0x934:
      case 0x935:
      case 0x936:
      case 0x945:
      case 0x946:
      case 0x947:
      case 0x948:
      case 0x949:
      case 0x965:
      case 0x968:
      case 0x969:
      case 0x96a:
      case 0x96b:
      case 0x96c:
      case 0x96d:
      case 0x96e:
      case 0x970:
      case 0x971:
      case 0x972:
      case 0x9ea:
        goto switchD_1401c3349_caseD_81e;
      case 0x903:
      case 0x904:
      case 0x905:
      case 0x916:
      case 0x917:
      case 0x918:
      case 0x919:
      case 0x91a:
      case 0x91d:
      case 0x91e:
      case 0x91f:
      case 0x92c:
      case 0x92d:
      case 0x999:
      case 0x99a:
      case 0x9e4:
      case 0x9e5:
        goto switchD_1401c3349_caseD_839;
      case 0x906:
      case 0x973:
      case 0x974:
      case 0x975:
      case 0x976:
        goto switchD_1401c3349_caseD_86c;
      case 0x90b:
      case 0x90c:
      case 0x90d:
      case 0x90e:
      case 0x90f:
      case 0x910:
      case 0x911:
      case 0x912:
      case 0x913:
      case 0x91b:
      case 0x91c:
      case 0x92a:
      case 0x92b:
      case 0x966:
      case 0x967:
      case 0x96f:
        goto switchD_1401c3349_caseD_83d;
      default:
        goto switchD_1401c3349_caseD_832;
      case 0x925:
      case 0x926:
      case 0x927:
        goto switchD_1401c3349_caseD_859;
      case 0x928:
      case 0x929:
        goto switchD_1401c3349_caseD_816;
      case 0x94a:
switchD_1401c33ad_caseD_94a:
        fVar3 = 2.0;
        fVar5 = 30.0;
        goto LAB_1401c3857;
      case 0x9cf:
      case 0x9d0:
      case 0x9d1:
switchD_1401c33ad_caseD_9cf:
        fVar3 = 20.0;
        break;
      case 0x9d2:
      case 0x9d3:
      case 0x9d4:
      case 0x9d5:
      case 0x9d6:
      case 0x9d7:
      case 0x9d8:
      case 0x9d9:
      case 0x9da:
      case 0x9db:
        fVar3 = 24.0;
        break;
      case 0x9dc:
      case 0x9dd:
        fVar3 = 28.0;
        break;
      case 0x9e3:
        uVar2 = 0x41f00000;
LAB_1401c33f8:
        uVar4 = 0x3fc00000;
        goto LAB_1401c3400;
      case 0x9e6:
      case 0x9e7:
        goto switchD_1401c3349_caseD_857;
      case 0x9f5:
        goto switchD_1401c3349_caseD_829;
      }
      goto LAB_1401c3848;
    }
    goto switchD_1401c3349_caseD_81e;
  }
  if (iVar1 < 0xc15) {
    if (iVar1 != 0xc14) {
      switch(iVar1) {
      case 0xa3c:
      case 0xa3d:
      case 0xa3e:
      case 0xa3f:
      case 0xa40:
      case 0xa41:
      case 0xa42:
      case 0xa43:
      case 0xa49:
      case 0xa4d:
      case 0xa4e:
      case 0xa4f:
      case 0xa50:
      case 0xa51:
      case 0xa52:
      case 0xa53:
      case 0xa54:
      case 0xa55:
      case 0xa56:
      case 0xa57:
      case 0xa58:
      case 0xa59:
      case 0xa5a:
      case 0xa5b:
      case 0xa5c:
      case 0xa5d:
      case 0xa5e:
      case 0xa5f:
      case 0xa60:
      case 0xa61:
      case 0xa62:
      case 0xa63:
      case 0xa64:
      case 0xa65:
      case 0xa66:
      case 0xa67:
      case 0xa68:
      case 0xa69:
      case 0xa6a:
      case 0xa6b:
      case 0xa6c:
      case 0xa6d:
      case 0xa6e:
      case 0xa6f:
      case 0xa70:
      case 0xa71:
      case 0xa72:
      case 0xa73:
      case 0xa74:
      case 0xa75:
      case 0xa76:
      case 0xa77:
      case 0xa78:
      case 0xa79:
      case 0xa7a:
      case 0xa7b:
      case 0xa7c:
      case 0xa7d:
      case 0xa7e:
      case 0xa7f:
      case 0xa80:
      case 0xa83:
      case 0xa84:
      case 0xa88:
      case 0xa89:
      case 0xa8a:
      case 0xa8b:
      case 0xa8c:
        goto switchD_1401c3349_caseD_81e;
      case 0xa44:
        uVar2 = 0x41f00000;
        uVar4 = 0x40092492;
        goto LAB_1401c3400;
      default:
        goto switchD_1401c3349_caseD_832;
      case 0xa81:
      case 0xa82:
        goto switchD_1401c33ad_caseD_94a;
      case 0xa86:
        fVar3 = 33.0;
        goto LAB_1401c3848;
      case 0xa87:
        break;
      }
    }
    goto switchD_1401c346e_caseD_a87;
  }
  if (iVar1 < 0xd25) {
    if (iVar1 == 0xd24) {
switchD_1401c346e_caseD_a87:
      fVar3 = 1.0;
    }
    else {
      switch(iVar1) {
      case 0xc15:
        fVar3 = 2.0;
        break;
      case 0xc16:
        fVar3 = 3.0;
        break;
      case 0xc17:
        fVar3 = 4.0;
        break;
      case 0xc18:
        fVar3 = 5.0;
        break;
      case 0xc19:
        fVar3 = 6.0;
        break;
      default:
        goto switchD_1401c3349_caseD_832;
      case 0xc27:
      case 0xc59:
      case 0xd11:
        goto switchD_1401c346e_caseD_a87;
      case 0xc30:
        goto switchD_1401c3349_caseD_816;
      case 0xc31:
        goto switchD_1401c3349_caseD_857;
      case 0xcba:
      case 0xcbb:
switchD_1401c34f8_caseD_cba:
        uVar2 = 0x41f00000;
        goto LAB_1401c3502;
      case 0xcca:
        goto switchD_1401c34f8_caseD_cca;
      case 0xcdc:
      case 0xcdd:
      case 0xcde:
        goto switchD_1401c3349_caseD_81e;
      case 0xd06:
        goto switchD_1401c3349_caseD_839;
      }
    }
    goto LAB_1401c3848;
  }
  if (iVar1 < 0xe78) {
    if (iVar1 != 0xe77) {
      switch(iVar1) {
      case 0xd31:
      case 0xd32:
      case 0xd33:
      case 0xd34:
        goto switchD_1401c3349_caseD_859;
      default:
        goto switchD_1401c3349_caseD_832;
      case 0xd3e:
      case 0xd3f:
      case 0xd40:
      case 0xd41:
        fVar3 = 19.0;
        break;
      case 0xd56:
      case 0xd57:
      case 0xd58:
      case 0xd59:
      case 0xd5a:
      case 0xd5b:
      case 0xd5c:
      case 0xd5d:
      case 0xd5e:
        fVar3 = 18.0;
        break;
      case 0xd65:
        goto switchD_1401c34f8_caseD_cca;
      case 0xd73:
      case 0xd74:
      case 0xd75:
      case 0xd76:
      case 0xd77:
      case 0xd78:
      case 0xd79:
      case 0xd7a:
      case 0xd7b:
      case 0xd7c:
      case 0xd7d:
      case 0xd7e:
      case 0xd7f:
      case 0xd8d:
      case 0xd8e:
      case 0xd8f:
      case 0xd90:
      case 0xd91:
      case 0xd92:
      case 0xd93:
      case 0xdd2:
      case 0xdd3:
        goto switchD_1401c3349_caseD_839;
      case 0xdad:
      case 0xdae:
      case 0xdaf:
      case 0xdb0:
      case 0xdb1:
      case 0xdb2:
      case 0xdb3:
      case 0xdb4:
      case 0xdb5:
      case 0xdb6:
      case 0xdb7:
      case 0xdb8:
      case 0xdb9:
      case 0xdba:
      case 0xdbb:
        goto switchD_1401c3349_caseD_857;
      case 0xdd8:
      case 0xdd9:
      case 0xdda:
      case 0xddb:
      case 0xddc:
      case 0xddd:
      case 0xdde:
      case 0xddf:
      case 0xde0:
      case 0xde1:
      case 0xde2:
      case 0xde3:
      case 0xde4:
      case 0xde5:
      case 0xde6:
      case 0xde7:
      case 0xde8:
      case 0xde9:
      case 0xdea:
      case 0xdeb:
      case 0xdec:
      case 0xded:
      case 0xdee:
        goto switchD_1401c33ad_caseD_9cf;
      case 0xe01:
      case 0xe03:
      case 0xe08:
        goto switchD_1401c3591_caseD_e01;
      case 0xe05:
      case 0xe06:
switchD_1401c3591_caseD_e05:
        uVar4 = 0x41700000;
        uVar2 = 0x3ff00000;
        goto LAB_1401c3611;
      case 0xe1a:
      case 0xe1b:
        goto switchD_1401c3349_caseD_81e;
      }
      goto LAB_1401c3848;
    }
switchD_1401c3591_caseD_e01:
    uVar2 = 0x41700000;
LAB_1401c3609:
    uVar4 = 0x3ff00000;
LAB_1401c3611:
    sx = std::bit_cast<float>((uint32_t)(uVar2));
    sy = std::bit_cast<float>((uint32_t)(uVar4));
    goto LAB_1401c3623;
  }
  if (iVar1 < 0xfc3) {
    if (iVar1 != 0xfc2) {
      switch(iVar1) {
      case 0xe79:
      case 0xe7a:
      case 0xe85:
      case 0xe86:
      case 0xe92:
      case 0xe93:
      case 0xe9f:
      case 0xea0:
      case 0xeac:
      case 0xead:
      case 0xeb7:
        goto switchD_1401c3591_caseD_e05;
      default:
        goto switchD_1401c3349_caseD_832;
      case 0xe7c:
      case 0xe83:
      case 0xe88:
      case 0xe90:
      case 0xe95:
      case 0xe9d:
      case 0xea2:
      case 0xeaa:
      case 0xeaf:
      case 0xeb6:
      case 0xeb9:
      case 0xebd:
      case 0xec3:
      case 0xecc:
        goto switchD_1401c3591_caseD_e01;
      case 0xe8e:
      case 0xe9b:
      case 0xea8:
        uVar2 = 0x41700000;
        break;
      case 0xed1:
        goto switchD_1401c3349_caseD_839;
      case 0xed5:
      case 0xed6:
      case 0xed7:
        uVar2 = 0x40200000;
      }
      goto LAB_1401c3502;
    }
switchD_1401c36b7_caseD_fce:
    sx = std::bit_cast<float>((uint32_t)(0x3ff00000));
    sy = std::bit_cast<float>((uint32_t)(0x3ff00000));
    goto LAB_1401c3623;
  }
  if (0x10cb < iVar1) {
    if (iVar1 != 0x10cc) {
      if (iVar1 == 0x10cf) goto switchD_1401c34f8_caseD_cca;
      if (iVar1 == 0x10da) goto switchD_1401c34f8_caseD_cba;
      if (iVar1 == 0x10f7) {
        uVar2 = 0x40f00000;
        uVar4 = 0x3ff00000;
        goto LAB_1401c3400;
      }
      if (iVar1 != 0x1101) goto switchD_1401c3349_caseD_832;
    }
switchD_1401c3349_caseD_839:
    fVar3 = 12.0;
    goto LAB_1401c3848;
  }
  if (iVar1 == 0x10cb) goto switchD_1401c3349_caseD_839;
  switch(iVar1) {
  case 0xfc3:
    uVar2 = 0x3fd55555;
    goto LAB_1401c3502;
  default:
    goto switchD_1401c3349_caseD_832;
  case 0xfce:
  case 0xfcf:
  case 0xfd1:
  case 0xfd3:
  case 0xfd4:
  case 0xfd5:
  case 0xfd6:
  case 0xfd8:
  case 0xfd9:
  case 0xfdb:
    goto switchD_1401c36b7_caseD_fce;
  case 0xfd0:
  case 0xfd2:
  case 0xfd7:
  case 0xff0:
  case 0x1016:
  case 0x1018:
    uVar2 = 0x3ff00000;
    uVar4 = 0x41700000;
    break;
  case 0xfda:
  case 0xfef:
  case 0x1019:
  case 0x106b:
    uVar2 = 0x41700000;
    uVar4 = 0x3ff00000;
    break;
  case 0xffa:
  case 0x1068:
  case 0x1072:
  case 0x1085:
  case 0x1088:
  case 0x1093:
  case 0x10a0:
  case 0x10a2:
  case 0x10a8:
    uVar2 = 0x41f00000;
    uVar4 = 0x3ff00000;
    break;
  case 0x1006:
  case 0x1007:
    goto switchD_1401c3349_caseD_839;
  case 0x1008:
  case 0x100b:
  case 0x101a:
    uVar2 = 0x40200000;
    uVar4 = 0x41f00000;
    break;
  case 0x1009:
  case 0x100a:
    uVar2 = 0x41f00000;
    uVar4 = 0x40200000;
    break;
  case 0x100c:
  case 0x100d:
  case 0x100e:
    uVar2 = 0x40400000;
    goto LAB_1401c3502;
  case 0x100f:
  case 0x1010:
  case 0x1011:
    uVar2 = 0x40700000;
    goto LAB_1401c3502;
  case 0x1012:
  case 0x1014:
  case 0x101f:
  case 0x1020:
  case 0x1021:
  case 0x1023:
    uVar2 = 0x40092492;
    goto LAB_1401c3502;
  case 0x1013:
  case 0x1022:
    uVar2 = 0x41700000;
    uVar4 = 0x40092492;
    break;
  case 0x101b:
  case 0x101d:
  case 0x101e:
  case 0x1024:
  case 0x1028:
  case 0x1029:
  case 0x102a:
  case 0x102b:
    uVar2 = 0x3fc00000;
LAB_1401c3502:
    sx = std::bit_cast<float>((uint32_t)(uVar2));
    sy = std::bit_cast<float>((uint32_t)(uVar2));
    goto code_r0x0001401c3644;
  case 0x101c:
    uVar2 = 0x3fc00000;
    uVar4 = 0x41700000;
    break;
  case 0x1025:
    uVar2 = 0x41700000;
    goto LAB_1401c33f8;
  case 0x1083:
switchD_1401c34f8_caseD_cca:
    uVar2 = 0x41f00000;
    goto LAB_1401c3609;
  case 0x1099:
  case 0x109a:
  case 0x109c:
    fVar3 = 27.0;
    goto LAB_1401c3848;
  case 0x109b:
    uVar2 = 0x3f8e38e4;
    uVar4 = 0x41f00000;
    break;
  case 0x109d:
    uVar2 = 0x41f00000;
    uVar4 = 0x3f8e38e4;
  }
LAB_1401c3400:
  sx = std::bit_cast<float>((uint32_t)(uVar4));
  sy = std::bit_cast<float>((uint32_t)(uVar2));
code_r0x0001401c3644:
  switch(iVar1) {
  case 0x9a8:
  case 0x9aa:
  case 0x9d7:
  case 0x9d8:
  case 0x9d9:
  case 0x9da:
  case 0x9db:
  case 0x9dd:
  case 0x9ed:
  case 0x9ef:
  case 0x9f1:
  case 0x9f3:
  case 0x9fb:
  case 0x9fd:
  case 0xa03:
  case 0xa05:
  case 0xa07:
  case 0xa09:
  case 0xa0b:
  case 0xa0d:
  case 0xa0f:
  case 0xa11:
  case 0xa13:
  case 0xa25:
switchD_1401c38a6_caseD_822:
    zDelta += 1;
    return;
  default:
    return;
  case 0x9f5:
    goto switchD_1401c38a6_caseD_829;
  }
}
// clang-format on
