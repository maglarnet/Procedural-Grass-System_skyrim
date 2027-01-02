// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <Windows.h>
#include <d3d11.h>
#include <array>
#include <cstdint>
#include <functional>
#include <stdexcept>
// Watches what a D3D11 context is asked to do, by standing in for entries of its method table while it lives. One at a time, on the thread that draws.
// The runtime puts faster methods of its own into that table after a first call, so every watched call takes the places back and keeps what it found there to call.
class ContextSpy {
public:
    struct Counts {
        unsigned maps{},waitingReads{},queries{},copies{},regionCopies{},clears{};
        std::uint64_t copiedBytes{};
    };
    explicit ContextSpy(ID3D11DeviceContext* context):table_(*reinterpret_cast<void***>(context)) {
        if(live)throw std::logic_error("one context spy at a time");
        live=this;Take();
    }
    ~ContextSpy() {for(auto& p:places_)if(table_[p.index]==p.ours)Write(p.index,p.original);live=nullptr;}
    ContextSpy(const ContextSpy&)=delete;ContextSpy& operator=(const ContextSpy&)=delete;
    Counts counts;
    // Asked before a resource is mapped to be read; anything but S_OK is what the caller gets instead.
    std::function<HRESULT(ID3D11Resource*)> onRead;
private:
    // Places in ID3D11DeviceContext's table: d3d11.h declares the methods in this order, after the seven of IUnknown and ID3D11DeviceChild.
    enum Place {kMap,kBegin,kRegion,kCopy,kClear};
    struct Entry {unsigned index;void* ours;void* original;};
    static inline ContextSpy* live{};
    void** table_;
    std::array<Entry,5> places_{{{14,reinterpret_cast<void*>(&Map),nullptr},{27,reinterpret_cast<void*>(&Begin),nullptr},
        {46,reinterpret_cast<void*>(&Region),nullptr},{47,reinterpret_cast<void*>(&Copy),nullptr},{51,reinterpret_cast<void*>(&Clear),nullptr}}};
    void Write(unsigned index,void* method) {
        DWORD was{};if(!VirtualProtect(table_+index,sizeof(void*),PAGE_EXECUTE_READWRITE,&was))throw std::runtime_error("the context's method table cannot be written");
        table_[index]=method;VirtualProtect(table_+index,sizeof(void*),was,&was);
    }
    void Take() {for(auto& p:places_)if(table_[p.index]!=p.ours) {p.original=table_[p.index];Write(p.index,p.ours);}}
    template<class F> static F* Original(Place place,F*) {return reinterpret_cast<F*>(live->places_[place].original);}
    static std::uint64_t BytesOf(ID3D11Resource* resource) {
        D3D11_RESOURCE_DIMENSION kind{};resource->GetType(&kind);if(kind!=D3D11_RESOURCE_DIMENSION_BUFFER)return 0;
        D3D11_BUFFER_DESC desc{};static_cast<ID3D11Buffer*>(resource)->GetDesc(&desc);return desc.ByteWidth;
    }
    static HRESULT STDMETHODCALLTYPE Map(ID3D11DeviceContext* c,ID3D11Resource* r,UINT s,D3D11_MAP type,UINT flags,D3D11_MAPPED_SUBRESOURCE* out) {
        ++live->counts.maps;
        if(type==D3D11_MAP_READ) {
            if(!(flags&D3D11_MAP_FLAG_DO_NOT_WAIT))++live->counts.waitingReads;
            if(live->onRead)if(const auto said=live->onRead(r);said!=S_OK)return said;
        }
        const auto result=Original(kMap,&Map)(c,r,s,type,flags,out);live->Take();return result;
    }
    static void STDMETHODCALLTYPE Begin(ID3D11DeviceContext* c,ID3D11Asynchronous* query) {++live->counts.queries;Original(kBegin,&Begin)(c,query);live->Take();}
    static void STDMETHODCALLTYPE Region(ID3D11DeviceContext* c,ID3D11Resource* to,UINT ts,UINT x,UINT y,UINT z,ID3D11Resource* from,UINT fs,const D3D11_BOX* box) {
        const auto bytes=BytesOf(from);++live->counts.regionCopies;live->counts.copiedBytes+=box&&bytes?box->right-box->left:bytes;
        Original(kRegion,&Region)(c,to,ts,x,y,z,from,fs,box);live->Take();
    }
    static void STDMETHODCALLTYPE Copy(ID3D11DeviceContext* c,ID3D11Resource* to,ID3D11Resource* from) {++live->counts.copies;live->counts.copiedBytes+=BytesOf(from);Original(kCopy,&Copy)(c,to,from);live->Take();}
    static void STDMETHODCALLTYPE Clear(ID3D11DeviceContext* c,ID3D11UnorderedAccessView* view,const UINT values[4]) {++live->counts.clears;Original(kClear,&Clear)(c,view,values);live->Take();}
};
