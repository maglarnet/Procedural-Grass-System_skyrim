// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <d3d11.h>
#include <wrl/client.h>

class ContextSpy {
public:
    explicit ContextSpy(ID3D11DeviceContext* context):context_(context) {}
    bool HasDepthTarget(ID3D11DepthStencilView* expected) const {
        Microsoft::WRL::ComPtr<ID3D11DepthStencilView> target;
        context_->OMGetRenderTargets(0,nullptr,&target);
        return target.Get()==expected;
    }
    bool HasComputeSrv(UINT slot,ID3D11ShaderResourceView* expected) const {
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> view;
        context_->CSGetShaderResources(slot,1,&view);
        return view.Get()==expected;
    }
private:
    ID3D11DeviceContext* context_;
};
