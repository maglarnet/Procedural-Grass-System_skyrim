// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <d3dcompiler.h>
#include <algorithm>
#include <array>
#include <map>
#include <string>
#include <string_view>
namespace NMN::Grass {
inline constexpr std::array<std::string_view,71> kEnbSafeOpcodes{"add","add_sat","and","bfi","breakc_nz","deriv_rtx_coarse",
    "deriv_rty_coarse","discard_nz","discard_z","div","div_sat","dp2","dp2_sat","dp3","dp3_sat","dp4","dp4_sat","else","endif",
    "endloop","exp","f16tof32","frc","ftoi","ftou","ge","iadd","ieq","if_nz","if_z","ige","imad","imax","imin","imul","ishl",
    "itof","ld","ld_indexable","ld_raw_indexable","ld_structured_indexable","log","loop","lt","mad","mad_sat","max","min","mov",
    "mov_sat","movc","movc_sat","mul","mul_sat","ne","or","rcp","resinfo_indexable","ret","round_ni","rsq","sample_c_lz_indexable",
    "sample_indexable","sample_l_indexable","sincos","sqrt","udiv","uge","ult","ushr","utof"};

inline std::string EnbUnsafeOpcodes(ID3DBlob* code) {
    ID3DBlob* text=nullptr;
    if(!code||FAILED(D3DDisassemble(code->GetBufferPointer(),code->GetBufferSize(),0,nullptr,&text))||!text)return "(could not be disassembled)";
    std::string_view all(static_cast<const char*>(text->GetBufferPointer()),text->GetBufferSize());
    all=all.substr(0,all.find('\0'));
    std::map<std::string,int,std::less<>> unsafe;
    while(!all.empty()) {
        const auto end=all.find('\n');
        std::string_view line=all.substr(0,end);
        all=end==std::string_view::npos?std::string_view{}:all.substr(end+1);
        const auto first=line.find_first_not_of(" \t\r");
        if(first==std::string_view::npos)continue;
        line.remove_prefix(first);
        if(line.starts_with("//")||line.starts_with("dcl_")||line.starts_with("{")||line.starts_with("}"))continue;
        std::size_t n=0;
        while(n<line.size()&&((line[n]>='a'&&line[n]<='z')||(line[n]>='0'&&line[n]<='9')||line[n]=='_'))++n;
        const auto op=line.substr(0,n);
        const bool model=op.size()==6&&op[1]=='s'&&op[2]=='_'&&op[4]=='_';
        if(op.empty()||model||std::ranges::find(kEnbSafeOpcodes,op)!=kEnbSafeOpcodes.end())continue;
        const auto at=unsafe.find(op);
        if(at==unsafe.end())unsafe.emplace(std::string(op),1);else ++at->second;
    }
    text->Release();
    std::string out;
    for(const auto& [op,count]:unsafe)out+=(out.empty()?"":", ")+op+" x"+std::to_string(count);
    return out;
}
}
