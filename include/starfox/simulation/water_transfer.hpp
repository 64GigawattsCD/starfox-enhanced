#pragma once
#include "starfox/simulation/arena_interior.hpp"
#include "starfox/state/archive.hpp"
#include <algorithm>
#include <cstdlib>

namespace starfox::simulation {
using WaterPoint=std::array<std::int32_t,3>;
// World-unit authored points run from submerged socket to airborne arrival.
// These sealed corridors do not enable ordinary Arwing flight underwater.
struct WaterTransferLane {
    std::uint32_t id{},body{},segment{};
    std::vector<WaterPoint> points;
    std::uint16_t ticks_per_leg{16};
    bool operator==(const WaterTransferLane&) const = default;
};
struct WaterTransferState {
    std::uint32_t lane{};
    std::uint16_t elapsed{};
    bool descending{};
    WaterPoint socket_offset{}; // Frozen Q8 displacement of the lower socket.
    bool operator==(const WaterTransferState&) const = default;
};
struct WaterTransferRequest {
    std::uint32_t lane{},segment{};
    WaterPoint position{}; // Actual source-tick core position, Q8.
    bool descending{};
    WaterPoint socket_offset{};
};
enum class WaterTransferResult {none,started,busy,wrong_segment,wrong_position,blocked};
// A stage adapter must authorize body ownership before begin(), retain sealed
// control until arrived(), and commit the destination layer before release().
// This component never changes mission progress, body health or ownership.
class SealedCoreTransfers {
public:
    static constexpr WaterPoint core_extent{24*256,24*256,24*256};
    SealedCoreTransfers(std::vector<WaterTransferLane> lanes,ArenaInterior interior,int surface_y)
        :lanes_(std::move(lanes)),interior_(std::move(interior)),surface_(surface_y) {
        if(lanes_.empty() || lanes_.size()>32 || surface_<-4096 || surface_>4096)
            throw std::invalid_argument("invalid water transfer layout");
        interior_.validate();
        std::sort(interior_.solids.begin(),interior_.solids.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        std::sort(lanes_.begin(),lanes_.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        std::uint32_t previous{};
        for(const auto& lane:lanes_) {
            if(!lane.id || lane.id==previous || !lane.body || lane.points.size()<2 || lane.points.size()>8
                || !lane.ticks_per_leg || lane.ticks_per_leg>120)
                throw std::invalid_argument("invalid water transfer lane");
            previous=lane.id;
            if(lane.points.front()[1]<surface_+24 || lane.points.back()[1]>surface_-24)
                throw std::invalid_argument("water transfer endpoints must clear the surface");
            for(const auto& point:lane.points)for(auto coordinate:point)
                if(coordinate<-8192 || coordinate>8192)throw std::invalid_argument("water transfer outside world");
            validate_path(lane,{});
        }
    }
    const std::array<WaterTransferState,2>& state() const noexcept {return state_;}
    const WaterTransferLane& lane(std::uint32_t id) const {return find(id);}
    const std::vector<WaterTransferLane>& lanes() const noexcept {return lanes_;}
    // Emergency ascent retraces the validated path without changing position.
    void return_to_air(unsigned pilot) {
        auto& s=state_.at(pilot);
        if(!s.lane || !s.descending)return;
        s.elapsed=static_cast<std::uint16_t>(duration(find(s.lane))-s.elapsed);s.descending=false;
    }
    // Only the owning lifecycle adapter may discard a dead core's reservation.
    void discard_dead_core(unsigned pilot) {state_.at(pilot)={};}
    bool arrived(unsigned pilot) const {const auto& s=state_.at(pilot);return s.lane && s.elapsed==duration(find(s.lane));}
    bool sealed(unsigned pilot) const {return state_.at(pilot).lane && !arrived(pilot);}
    WaterPoint position(unsigned pilot) const {
        const auto& s=state_.at(pilot);if(!s.lane)throw std::logic_error("idle core has no transfer position");
        const auto& lane=find(s.lane);
        const auto t=s.descending?duration(lane)-s.elapsed:s.elapsed;
        if(t==duration(lane))return scaled(lane.points.back());
        const auto leg=t/lane.ticks_per_leg,offset=t%lane.ticks_per_leg;
        auto point=point_at(lane,leg,s.socket_offset);const auto next=point_at(lane,leg+1,s.socket_offset);
        for(unsigned axis=0;axis<3;++axis)point[axis]+=std::int64_t(next[axis]-point[axis])*offset/lane.ticks_per_leg;
        return point;
    }
    std::array<WaterTransferResult,2> begin(const std::array<WaterTransferRequest,2>& requests,bool paused=false) {
        if(paused)return {};
        // Validate IDs first; malformed input never partially starts a transfer.
        for(const auto& request:requests)if(request.lane)find(request.lane);
        std::array<WaterTransferResult,2> results{};
        for(unsigned p=0;p<2;++p) {
            const auto& r=requests[p];if(!r.lane)continue;
            const auto& lane=find(r.lane);auto& result=results[p];
            if(state_[p].lane){result=WaterTransferResult::busy;continue;}
            if(r.segment!=lane.segment){result=WaterTransferResult::wrong_segment;continue;}
            try{validate_path(lane,r.socket_offset);}catch(const std::invalid_argument&){result=WaterTransferResult::blocked;continue;}
            if(state_[1-p].lane && conflict(lane,r.socket_offset,find(state_[1-p].lane),state_[1-p].socket_offset))result=WaterTransferResult::busy;
            else if(r.position!=point_at(lane,r.descending?unsigned(lane.points.size()-1):0,r.socket_offset))result=WaterTransferResult::wrong_position;
            else {state_[p]={r.lane,0,r.descending,r.socket_offset};result=WaterTransferResult::started;}
        }
        return results;
    }
    void tick(bool paused=false) {
        if(paused)return;
        for(auto& s:state_)if(s.lane && s.elapsed<duration(find(s.lane)))++s.elapsed;
    }
    void release(unsigned pilot) {
        if(!arrived(pilot))throw std::logic_error("cannot release an unfinished sealed transfer");
        state_.at(pilot)={};
    }
    std::vector<std::uint8_t> save_state() const {
        const bool dynamic=std::any_of(state_.begin(),state_.end(),[](const auto& s){return s.socket_offset!=WaterPoint{};});
        state::Writer out;const auto binding=layout_bytes(dynamic);out.fixed(std::span<const std::uint8_t>{binding});
        for(const auto& s:state_){out(s.lane,s.elapsed,s.descending);if(dynamic)out(s.socket_offset);}
        return out.bytes();
    }
    void load_state(std::span<const std::uint8_t> bytes) {
        if(bytes.size()>16384)throw std::invalid_argument("oversized water transfer save");
        const bool dynamic=bytes.size()>=4 && bytes[3]==0x32;
        state::Reader in{bytes};const auto expected=layout_bytes(dynamic);auto actual=expected;
        in.fixed(std::span<std::uint8_t>{actual});if(actual!=expected)throw std::invalid_argument("water transfer layout differs");
        std::array<WaterTransferState,2> saved{};
        for(auto& s:saved) {
            in(s.lane,s.elapsed,s.descending);if(dynamic)in(s.socket_offset);
            if(s.lane?s.elapsed>duration(find(s.lane)):(s.elapsed || s.descending || s.socket_offset!=WaterPoint{}))throw std::invalid_argument("invalid transfer progress");
            if(s.lane)validate_path(find(s.lane),s.socket_offset);
        }
        in.finish();
        if(saved[0].lane && saved[1].lane && conflict(find(saved[0].lane),saved[0].socket_offset,find(saved[1].lane),saved[1].socket_offset))
            throw std::invalid_argument("conflicting saved transfer reservations");
        state_=saved;
    }
private:
    std::vector<WaterTransferLane> lanes_;ArenaInterior interior_;int surface_{};
    std::array<WaterTransferState,2> state_{};
    static WaterPoint scaled(WaterPoint p){for(auto& v:p)v*=256;return p;}
    static WaterPoint point_at(const WaterTransferLane& lane,unsigned index,const WaterPoint& offset) {
        auto p=scaled(lane.points.at(index));
        if(index==0)for(unsigned k=0;k<3;++k) {
            const auto coordinate=std::int64_t(p[k])+offset[k];
            if(coordinate<-8192*256 || coordinate>8192*256)throw std::invalid_argument("moved socket outside world");
            p[k]=static_cast<std::int32_t>(coordinate);
        }
        return p;
    }
    void validate_path(const WaterTransferLane& lane,const WaterPoint& offset) const {
        if(point_at(lane,0,offset)[1]<(surface_+24)*256)throw std::invalid_argument("moved socket above water");
        for(unsigned i=1;i<lane.points.size();++i) {
            const auto from=point_at(lane,i-1,offset),to=point_at(lane,i,offset);
            if(from==to || to[1]>from[1])throw std::invalid_argument("ascent must not dive or repeat a point");
            for(unsigned axis=0;axis<3;++axis)if(std::abs(to[axis]-from[axis])>32*256*lane.ticks_per_leg)
                throw std::invalid_argument("water transfer is too fast");
            if(interior_.sweep(from,to,core_extent))throw std::invalid_argument("obstructed water transfer corridor");
            auto prior=from;
            for(unsigned step=1;step<=lane.ticks_per_leg;++step) {
                auto point=from;
                for(unsigned axis=0;axis<3;++axis)point[axis]+=std::int64_t(to[axis]-from[axis])*step/lane.ticks_per_leg;
                if(interior_.sweep(prior,point,core_extent))throw std::invalid_argument("obstructed rounded transfer step");
                prior=point;
            }
        }
    }
    static unsigned duration(const WaterTransferLane& lane){return unsigned(lane.points.size()-1)*lane.ticks_per_leg;}
    const WaterTransferLane& find(std::uint32_t id) const {
        for(const auto& lane:lanes_)if(lane.id==id)return lane;
        throw std::invalid_argument("unknown water transfer lane");
    }
    static bool conflict(const WaterTransferLane& a,const WaterPoint& offset_a,const WaterTransferLane& b,const WaterPoint& offset_b) {
        if(a.body==b.body)return true;
        // Reserve whole swept boxes, including arrival, until layer handoff.
        // Conservative diagonal overlap may serialize otherwise safe corridors.
        for(unsigned i=1;i<a.points.size();++i)for(unsigned j=1;j<b.points.size();++j) {
            bool overlap=true;
            const auto a0=point_at(a,i-1,offset_a),a1=point_at(a,i,offset_a),b0=point_at(b,j-1,offset_b),b1=point_at(b,j,offset_b);
            for(unsigned k=0;k<3;++k)if(std::max(a0[k],a1[k])+48*256<std::min(b0[k],b1[k])
                || std::max(b0[k],b1[k])+48*256<std::min(a0[k],a1[k]))overlap=false;
            if(overlap)return true;
        }
        return false;
    }
    std::vector<std::uint8_t> layout_bytes(bool dynamic=false) const {
        state::Writer out;out(std::uint32_t{dynamic?0x32525457U:0x31525457U},std::int32_t(surface_),std::uint8_t(lanes_.size()));
        for(const auto& lane:lanes_)out(lane.id,lane.body,lane.segment,lane.ticks_per_leg,lane.points);
        out(std::uint8_t(interior_.solids.size()));
        for(const auto& solid:interior_.solids)out(solid.id,solid.minimum,solid.maximum);
        return out.bytes();
    }
};
}
