// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <bit>
#include <cstdint>
#include <numeric>
#include <optional>
#include <span>
#include <vector>
namespace NMN::Grass {
struct PendingScan {unsigned candidates{},words{},skipped{};};
class PendingCells {
public:
    PendingCells()=default;
    PendingCells(unsigned count,unsigned start,unsigned step) {
        if(!count||std::gcd(step,count)!=1)return;
        count_=pending_=remaining_=count;powerOfTwo_=std::has_single_bit(count);start_=start%count;step_=step%count;
        std::int64_t a=count,b=step_,old=0,next=1;
        while(b) {const auto q=a/b,rest=a-q*b,value=old-q*next;a=b;b=rest;old=next;next=value;}
        inverse_=static_cast<unsigned>(old<0?old+count:old);
        bits_.assign((static_cast<std::size_t>(count)+63)/64,~std::uint64_t{});
        if(count%64)bits_.back()=(std::uint64_t{1}<<(count%64))-1;
    }
    bool Ready() const {return pending_&&remaining_;}
    unsigned Pending() const {return pending_;}
    std::vector<std::uint64_t> EmptyMask() const {return std::vector<std::uint64_t>(bits_.size());}
    void Include(std::vector<std::uint64_t>& mask,unsigned cell) const {
        if(cell<count_&&mask.size()==bits_.size()) {const auto ordinal=Ordinal(cell);mask[ordinal/64]|=std::uint64_t{1}<<(ordinal%64);}
    }
    void Wake() {if(pending_)remaining_=count_;}
    std::optional<unsigned> Next(PendingScan& stats,std::span<const std::uint64_t> eligible={}) {
        if(!eligible.empty()&&eligible.size()!=bits_.size())return {};
        while(Ready()) {
            const unsigned word=cursor_/64;
            const auto end=static_cast<unsigned>(std::min({static_cast<std::uint64_t>(count_),static_cast<std::uint64_t>(cursor_)+remaining_,static_cast<std::uint64_t>(word+1)*64}));
            ++stats.words;
            auto bits=bits_[word]&(~std::uint64_t{}<<(cursor_%64));
            if(!eligible.empty())bits&=eligible[word];
            if(end%64)bits&=(std::uint64_t{1}<<(end%64))-1;
            if(bits) {
                const unsigned ordinal=word*64+std::countr_zero(bits),advance=ordinal-cursor_+1;
                stats.skipped+=advance-1;++stats.candidates;Advance(advance);
                return Modulo(start_+static_cast<std::uint64_t>(ordinal)*step_);
            }
            const auto advance=end-cursor_;stats.skipped+=advance;Advance(advance);
        }
        return {};
    }
    void Resolve(unsigned cell) {
        if(cell>=count_)return;const auto ordinal=Ordinal(cell);auto& word=bits_[ordinal/64];const auto mask=std::uint64_t{1}<<(ordinal%64);
        if(word&mask) {word&=~mask;--pending_;}
    }
    void Reopen(unsigned cell) {
        if(cell>=count_)return;const auto ordinal=Ordinal(cell);auto& word=bits_[ordinal/64];const auto mask=std::uint64_t{1}<<(ordinal%64);
        if(!(word&mask)) {word|=mask;++pending_;}
        if(!deferred_.empty()&&(deferred_[ordinal/64]&mask)) {deferred_[ordinal/64]&=~mask;--deferredCount_;}
        Wake();
    }
    void Defer(unsigned cell) {
        if(cell>=count_)return;const auto ordinal=Ordinal(cell);auto& word=bits_[ordinal/64];const auto mask=std::uint64_t{1}<<(ordinal%64);
        if(!(word&mask))return;
        word&=~mask;--pending_;
        if(deferred_.empty())deferred_.assign(bits_.size(),0);
        deferred_[ordinal/64]|=mask;++deferredCount_;
    }
    void Recall() {
        if(!deferredCount_)return;
        for(std::size_t i=0;i<bits_.size();++i) {bits_[i]|=deferred_[i];deferred_[i]=0;}
        pending_+=deferredCount_;deferredCount_=0;Wake();
    }
    unsigned Deferred() const {return deferredCount_;}
    bool Decided(unsigned cell) const {
        if(cell>=count_)return false;const auto ordinal=Ordinal(cell);const auto mask=std::uint64_t{1}<<(ordinal%64);
        return !(bits_[ordinal/64]&mask)&&(deferred_.empty()||!(deferred_[ordinal/64]&mask));
    }
private:
    unsigned Modulo(std::uint64_t value) const {return powerOfTwo_?static_cast<unsigned>(value)&(count_-1):static_cast<unsigned>(value%count_);}
    unsigned Ordinal(unsigned cell) const {return Modulo(static_cast<std::uint64_t>(Modulo(static_cast<std::uint64_t>(cell)+count_-start_))*inverse_);}
    void Advance(unsigned count) {remaining_-=count;cursor_+=count;if(cursor_==count_)cursor_=0;}
    unsigned count_{},start_{},step_{},inverse_{},cursor_{},remaining_{},pending_{},deferredCount_{};
    bool powerOfTwo_{};
    std::vector<std::uint64_t> bits_,deferred_;
};
}
