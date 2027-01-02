#pragma once
#include "starfox/assets/bps.hpp"
#include <algorithm>
#include <bit>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace starfox::audio {
struct SpeechIdentity {
    std::string campaign;
    std::uint32_t revision{},manifest{},base_crc{};
    bool operator==(const SpeechIdentity&) const = default;
};
struct SpeechProfile {std::string id,description;};
struct SpeechClip {
    std::string id,text,profile;
    std::uint8_t priority{};
    std::vector<std::int16_t> samples; // Mono 32 kHz, at most 30 seconds.
};
struct SpeechCache {
    SpeechIdentity identity;
    std::vector<SpeechProfile> profiles;
    std::vector<SpeechClip> clips;
    const SpeechClip* find(std::string_view id,std::string_view text) const noexcept {
        const auto found=std::lower_bound(clips.begin(),clips.end(),id,[](const auto& clip,auto key){return clip.id<key;});
        return found!=clips.end() && found->id==id && found->text==text?&*found:nullptr;
    }
};
inline constexpr std::size_t speech_cache_limit=64*1024*1024;
inline SpeechCache decode_speech_cache(std::span<const std::uint8_t> bytes) {
    const auto require=[](bool value){if(!value)throw std::invalid_argument("Invalid or incompatible speech cache");};
    require(bytes.size()>=29 && bytes.size()<=speech_cache_limit);
    constexpr std::string_view magic="SFEVOICE1";
    require(std::equal(magic.begin(),magic.end(),bytes.begin()));
    std::size_t offset=9;const auto end=bytes.size()-4;
    const auto word=[&](unsigned count){require(offset<=end && count<=end-offset);std::uint32_t value=0;for(unsigned i=0;i<count;++i)value|=std::uint32_t(bytes[offset++])<<(8*i);return value;};
    const auto text=[&](unsigned maximum){const auto size=word(2);require(size>0 && size<=maximum && size<=end-offset);std::string value(reinterpret_cast<const char*>(bytes.data()+offset),size);offset+=size;require(value.find('\0')==std::string::npos);return value;};
    const auto identifier=[&](){auto value=text(64);require(value.front()>='a' && value.front()<='z');require(std::all_of(value.begin(),value.end(),[](char c){return (c>='a' && c<='z') || (c>='0' && c<='9') || c=='_' || c=='-';}));return value;};
    const auto stored=std::uint32_t(bytes[end])|(std::uint32_t(bytes[end+1])<<8)|(std::uint32_t(bytes[end+2])<<16)|(std::uint32_t(bytes[end+3])<<24);
    require(stored==assets::crc32(bytes.first(end)));
    SpeechCache cache;cache.identity={identifier(),word(4),word(4),word(4)};
    require(cache.identity.revision>=1 && cache.identity.revision<=2147483647);
    const auto profiles=word(2);require(profiles>=1 && profiles<=64);
    for(unsigned i=0;i<profiles;++i){SpeechProfile profile{identifier(),text(2048)};require(cache.profiles.empty() || cache.profiles.back().id<profile.id);cache.profiles.push_back(std::move(profile));}
    const auto clips=word(2);require(clips>=1 && clips<=512);
    for(unsigned i=0;i<clips;++i) {
        SpeechClip clip;clip.id=identifier();clip.text=text(255);clip.profile=identifier();clip.priority=static_cast<std::uint8_t>(word(1));
        require(clip.priority<=3 && (cache.clips.empty() || cache.clips.back().id<clip.id));
        require(std::all_of(clip.text.begin(),clip.text.end(),[](unsigned char c){return c>=32 && c<=126;}));
        require(std::any_of(cache.profiles.begin(),cache.profiles.end(),[&](const auto& profile){return profile.id==clip.profile;}));
        const auto frames=word(4);require(frames>=1 && frames<=30*32000 && frames<=(end-offset)/2);
        clip.samples.reserve(frames);
        for(unsigned frame=0;frame<frames;++frame)clip.samples.push_back(std::bit_cast<std::int16_t>(static_cast<std::uint16_t>(word(2))));
        cache.clips.push_back(std::move(clip));
    }
    require(offset==end);return cache;
}

inline SpeechCache decode_speech_cache(std::span<const std::uint8_t> bytes,const SpeechIdentity& expected) {
    auto cache=decode_speech_cache(bytes);
    if(cache.identity!=expected)throw std::invalid_argument("Invalid or incompatible speech cache");
    return cache;
}

// Presentation-only playback state. Cache storage must outlive this player.
// No file access, generation or simulation mutation occurs while mixing.
class SpeechPlayer {
public:
    bool trigger(const SpeechClip& clip) noexcept {
        if(clip.samples.empty() || clip.priority>3)return false;
        if(current_ && clip.priority<current_->priority)return false;
        current_=&clip;cursor_=0;return true;
    }
    void cancel() noexcept {current_=nullptr;cursor_=0;}
    bool active() const noexcept {return current_!=nullptr;}
    std::size_t cursor() const noexcept {return cursor_;}
    void mix(std::span<std::int16_t> stereo,unsigned volume,bool paused=false) noexcept {
        if(paused || !current_)return;
        volume=std::min(volume,100U);
        for(std::size_t frame=0;frame<stereo.size()/2 && current_;++frame) {
            const auto voice=std::int32_t(current_->samples[cursor_++])*std::int32_t(volume)/100;
            for(unsigned channel=0;channel<2;++channel){auto& sample=stereo[frame*2+channel];sample=static_cast<std::int16_t>(std::clamp(std::int32_t(sample)+voice,-32768,32767));}
            if(cursor_==current_->samples.size())cancel();
        }
    }
private:
    const SpeechClip* current_{};
    std::size_t cursor_{};
};
}
