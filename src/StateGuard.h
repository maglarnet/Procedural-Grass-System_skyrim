// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 NearMidnightNow (NMN).

#pragma once

#include <d3d11.h>

#include <cstdint>

namespace NMN::Grass
{
	class StateGuard
	{
	public:
		static constexpr UINT kSlots = 6;
		static constexpr UINT kCsUavs = 8;
		static constexpr UINT kCsSrvs = 28;
		static constexpr UINT kVertexBuffers = 3;

		explicit StateGuard(ID3D11DeviceContext* a_context) :
			_context(a_context)
		{
			_context->OMGetRenderTargetsAndUnorderedAccessViews(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, _rtvs, &_dsv, 0, D3D11_PS_CS_UAV_REGISTER_COUNT, _uavs);
			_context->OMGetDepthStencilState(&_depthState, &_stencilRef);
			_context->OMGetBlendState(&_blendState, _blendFactor, &_sampleMask);
			_context->RSGetState(&_rasterState);
			_context->GetPredication(&_predicate, &_predicateValue);
			_context->IAGetPrimitiveTopology(&_topology);
			_context->IAGetInputLayout(&_inputLayout);
			_vsCount = kMaxInstances;
			_psCount = kMaxInstances;
			_gsCount = _hsCount = _dsCount = _csCount = kMaxInstances;
			_context->VSGetShader(&_vs, _vsInstances, &_vsCount);
			_context->PSGetShader(&_ps, _psInstances, &_psCount);
			_context->GSGetShader(&_gs, _gsInstances, &_gsCount);
			_context->HSGetShader(&_hs, _hsInstances, &_hsCount);
			_context->DSGetShader(&_ds, _dsInstances, &_dsCount);
			_context->VSGetShaderResources(0, kSlots, _vsSRV);
			_context->PSGetShaderResources(0, kSlots, _psSRV);
			_context->VSGetConstantBuffers(0, kSlots, _vsCB);
			_context->PSGetConstantBuffers(0, kSlots, _psCB);
			_context->PSGetSamplers(0, kSlots, _psSamplers);
			_context->CSGetShader(&_cs, _csInstances, &_csCount);
			_context->CSGetShaderResources(0, kCsSrvs, _csSRV);
			_context->CSGetUnorderedAccessViews(0, kCsUavs, _csUAV);
			_context->CSGetConstantBuffers(0, kSlots, _csCB);
			_context->IAGetVertexBuffers(0, kVertexBuffers, _vertexBuffers, _strides, _offsets);
			_context->IAGetIndexBuffer(&_indexBuffer, &_indexFormat, &_indexOffset);
			_viewportCount = D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;
			_context->RSGetViewports(&_viewportCount, _viewports);
			_scissorCount = D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;
			_context->RSGetScissorRects(&_scissorCount, _scissors);
		}

		~StateGuard()
		{
			UINT firstUav = D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT;
			for (UINT i = 0; i < D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT; ++i) {
				if (_uavs[i]) {
					firstUav = i;
					break;
				}
			}
			if (firstUav < D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT) {
				UINT keepCounts[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT];
				for (auto& c : keepCounts) {
					c = static_cast<UINT>(-1);
				}
				_context->OMSetRenderTargetsAndUnorderedAccessViews(firstUav, _rtvs, _dsv, firstUav,
					D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT - firstUav, _uavs + firstUav, keepCounts);
			} else {
				_context->OMSetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, _rtvs, _dsv);
			}
			_context->OMSetDepthStencilState(_depthState, _stencilRef);
			_context->OMSetBlendState(_blendState, _blendFactor, _sampleMask);
			_context->RSSetState(_rasterState);
			_context->SetPredication(_predicate, _predicateValue);
			_context->IASetPrimitiveTopology(_topology);
			_context->IASetInputLayout(_inputLayout);
			_context->VSSetShader(_vs, _vsInstances, _vsCount);
			_context->PSSetShader(_ps, _psInstances, _psCount);
			_context->GSSetShader(_gs, _gsInstances, _gsCount);
			_context->HSSetShader(_hs, _hsInstances, _hsCount);
			_context->DSSetShader(_ds, _dsInstances, _dsCount);
			_context->VSSetShaderResources(0, kSlots, _vsSRV);
			_context->PSSetShaderResources(0, kSlots, _psSRV);
			_context->VSSetConstantBuffers(0, kSlots, _vsCB);
			_context->PSSetConstantBuffers(0, kSlots, _psCB);
			_context->PSSetSamplers(0, kSlots, _psSamplers);
			_context->CSSetShader(_cs, _csInstances, _csCount);
			_context->CSSetShaderResources(0, kCsSrvs, _csSRV);
			UINT keepCounts[kCsUavs];
			for (auto& c : keepCounts) {
				c = static_cast<UINT>(-1);
			}
			_context->CSSetUnorderedAccessViews(0, kCsUavs, _csUAV, keepCounts);
			_context->CSSetConstantBuffers(0, kSlots, _csCB);
			_context->IASetVertexBuffers(0, kVertexBuffers, _vertexBuffers, _strides, _offsets);
			_context->IASetIndexBuffer(_indexBuffer, _indexFormat, _indexOffset);
			_context->RSSetViewports(_viewportCount, _viewports);
			_context->RSSetScissorRects(_scissorCount, _scissors);

			for (auto*& p : _vertexBuffers) Drop(p);
			Drop(_indexBuffer);
			for (auto*& p : _rtvs) Drop(p);
			for (auto*& p : _uavs) Drop(p);
			Drop(_dsv);
			Drop(_depthState);
			Drop(_blendState);
			Drop(_rasterState);
			Drop(_predicate);
			Drop(_inputLayout);
			Drop(_vs);
			Drop(_ps);
			Drop(_gs);
			Drop(_hs);
			Drop(_ds);
			for (UINT i = 0; i < _vsCount && i < kMaxInstances; ++i) Drop(_vsInstances[i]);
			for (UINT i = 0; i < _psCount && i < kMaxInstances; ++i) Drop(_psInstances[i]);
			for (UINT i = 0; i < _gsCount && i < kMaxInstances; ++i) Drop(_gsInstances[i]);
			for (UINT i = 0; i < _hsCount && i < kMaxInstances; ++i) Drop(_hsInstances[i]);
			for (UINT i = 0; i < _dsCount && i < kMaxInstances; ++i) Drop(_dsInstances[i]);
			for (UINT i = 0; i < _csCount && i < kMaxInstances; ++i) Drop(_csInstances[i]);
			for (auto*& p : _vsSRV) Drop(p);
			for (auto*& p : _psSRV) Drop(p);
			for (auto*& p : _vsCB) Drop(p);
			for (auto*& p : _psCB) Drop(p);
			for (auto*& p : _psSamplers) Drop(p);
			Drop(_cs);
			for (auto*& p : _csSRV) Drop(p);
			for (auto*& p : _csUAV) Drop(p);
			for (auto*& p : _csCB) Drop(p);
		}

		StateGuard(const StateGuard&) = delete;
		StateGuard& operator=(const StateGuard&) = delete;

	private:
		static constexpr UINT kMaxInstances = 256;

		template <class T>
		static void Drop(T*& a_object)
		{
			if (a_object) {
				a_object->Release();
				a_object = nullptr;
			}
		}

		ID3D11DeviceContext*       _context{ nullptr };
		ID3D11RenderTargetView*    _rtvs[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT]{};
		ID3D11UnorderedAccessView* _uavs[D3D11_PS_CS_UAV_REGISTER_COUNT]{};
		ID3D11DepthStencilView*    _dsv{ nullptr };
		ID3D11DepthStencilState*   _depthState{ nullptr };
		ID3D11BlendState*          _blendState{ nullptr };
		ID3D11RasterizerState*     _rasterState{ nullptr };
		ID3D11Predicate*           _predicate{ nullptr };
		BOOL                       _predicateValue{ FALSE };
		ID3D11InputLayout*         _inputLayout{ nullptr };
		ID3D11VertexShader*        _vs{ nullptr };
		ID3D11PixelShader*         _ps{ nullptr };
		ID3D11GeometryShader*      _gs{ nullptr };
		ID3D11HullShader*          _hs{ nullptr };
		ID3D11DomainShader*        _ds{ nullptr };
		ID3D11ClassInstance*       _vsInstances[kMaxInstances]{};
		ID3D11ClassInstance*       _psInstances[kMaxInstances]{};
		ID3D11ClassInstance*       _gsInstances[kMaxInstances]{};
		ID3D11ClassInstance*       _hsInstances[kMaxInstances]{};
		ID3D11ClassInstance*       _dsInstances[kMaxInstances]{};
		ID3D11ClassInstance*       _csInstances[kMaxInstances]{};
		UINT                       _gsCount{}, _hsCount{}, _dsCount{}, _csCount{};
		UINT                       _vsCount{ 0 };
		UINT                       _psCount{ 0 };
		ID3D11ShaderResourceView*  _vsSRV[kSlots]{};
		ID3D11ShaderResourceView*  _psSRV[kSlots]{};
		ID3D11Buffer*              _vsCB[kSlots]{};
		ID3D11Buffer*              _psCB[kSlots]{};
		ID3D11SamplerState*        _psSamplers[kSlots]{};
		ID3D11ComputeShader*       _cs{ nullptr };
		ID3D11ShaderResourceView*  _csSRV[kCsSrvs]{};
		ID3D11UnorderedAccessView* _csUAV[kCsUavs]{};
		ID3D11Buffer*              _csCB[kSlots]{};
		ID3D11Buffer*              _vertexBuffers[kVertexBuffers]{};
		UINT                       _strides[kVertexBuffers]{};
		UINT                       _offsets[kVertexBuffers]{};
		ID3D11Buffer*              _indexBuffer{ nullptr };
		DXGI_FORMAT                _indexFormat{ DXGI_FORMAT_UNKNOWN };
		UINT                       _indexOffset{ 0 };
		D3D11_VIEWPORT             _viewports[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE]{};
		UINT                       _viewportCount{ 0 };
		D3D11_RECT                 _scissors[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE]{};
		UINT                       _scissorCount{ 0 };
		UINT                       _stencilRef{ 0 };
		FLOAT                      _blendFactor[4]{};
		UINT                       _sampleMask{ 0 };
		D3D11_PRIMITIVE_TOPOLOGY   _topology{ D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED };
	};
}
