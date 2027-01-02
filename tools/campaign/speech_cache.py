"""Compile existing speech WAVs into an offline, dialogue-bound cache.

No generation service is contacted. Cache preparation never runs in gameplay.
"""
import argparse
import json
from pathlib import Path, PurePosixPath
import struct
import wave
import zlib
from project import load,validate,require,obj,array,ident,integer

MAX_CACHE=64*1024*1024
MAX_CLIP_FRAMES=30*32000


def radio_pcm(data):
    """Version-1 narrow-band treatment, fixed integer arithmetic at 32 kHz.

    A DC-blocking high pass, two low-pass sections and a soft peak limiter.
    No noise, tail, resampling or runtime DSP is added. Keep these coefficients
    stable for reproducible radio-v1 manifests; future tunings need a new name.
    """
    def rounded(value,denominator):
        magnitude=(abs(value)+denominator//2)//denominator
        return magnitude if value>=0 else -magnitude
    previous=high=low1=low2=0;output=bytearray(len(data))
    for index,(sample,) in enumerate(struct.iter_unpack('<h',data)):
        sample*=65536 # Retain fractional state so rounding cannot leave an audible DC tail.
        high=sample-previous+rounded(high*61604,65536);previous=sample
        low1+=rounded((high-low1)*22938,65536)
        low2+=rounded((low1-low2)*22938,65536)
        gained=rounded(low2*3,2*65536)
        limited=rounded(gained*26214,26214+abs(gained))
        struct.pack_into('<h',output,index*2,limited)
    return bytes(output)


def pcm(path):
    require(path.stat().st_size<=8*1024*1024,'speech WAV','file exceeds 8 MiB')
    with wave.open(str(path),'rb') as audio:
        channels=audio.getnchannels();frames=audio.getnframes()
        require(audio.getcomptype()=='NONE' and audio.getsampwidth()==2 and channels in (1,2)
                and audio.getframerate()==32000,'speech WAV','expected 32 kHz signed 16-bit mono/stereo PCM')
        require(1<=frames<=MAX_CLIP_FRAMES,'speech WAV','expected at most 30 seconds of nonempty audio')
        data=audio.readframes(frames)
        require(len(data)==frames*channels*2,'speech WAV','truncated PCM data')
    if channels==1:return data
    # Integer averaging prevents clipping and makes cache generation reproducible.
    mono=bytearray(frames*2)
    for index,(left,right) in enumerate(struct.iter_unpack('<hh',data)):
        total=left+right;sample=total//2 if total>=0 else -((-total)//2)
        struct.pack_into('<h',mono,index*2,sample)
    return bytes(mono)


def compile_cache(project,manifest,root):
    validate(project);obj(manifest,'format_version profiles clips','speech manifest')
    integer(manifest['format_version'],1,1,'speech manifest version')
    array(manifest['profiles'],'profiles',64);array(manifest['clips'],'clips',512)
    require(manifest['profiles'] and manifest['clips'],'speech manifest','provide profiles and clips')
    profiles={}
    for profile in manifest['profiles']:
        obj(profile,'id description','voice profile');ident(profile['id'],'voice profile.id')
        description=profile['description']
        require(type(description) is str and 1<=len(description)<=512 and all(c.isprintable() for c in description),'voice profile','expected readable description up to 512 characters')
        require(profile['id'] not in profiles,'voice profiles','duplicate ID');profiles[profile['id']]=description
    lines={line['id']:line for line in project.get('dialogue',[])}
    root=Path(root).resolve();clips=[];seen=set();treatments={}
    for clip in manifest['clips']:
        keys='dialogue profile file priority'
        if type(clip) is dict and 'treatment' in clip:keys+=' treatment'
        obj(clip,keys,'speech clip');identity=clip['dialogue']
        ident(identity,'speech clip.dialogue');ident(clip['profile'],'speech clip.profile')
        require(identity in lines and identity not in seen,'speech clip','unknown or duplicate dialogue ID');seen.add(identity)
        require(clip['profile'] in profiles,'speech clip','unknown voice profile');integer(clip['priority'],0,3,'speech clip.priority')
        name=clip['file'];require(type(name) is str and name and '\\' not in name and ':' not in name,'speech clip.file','use a relative path with forward slashes')
        relative=PurePosixPath(name)
        require(not relative.is_absolute() and '..' not in relative.parts,'speech clip.file','path must stay inside the manifest directory')
        path=(root/relative).resolve();require(path.is_relative_to(root),'speech clip.file','path resolves outside manifest directory')
        treatment=clip.get('treatment','dry')
        require(treatment in ('dry','radio-v1'),'speech clip.treatment','expected dry or radio-v1')
        samples=pcm(path)
        if treatment=='radio-v1':samples=radio_pcm(samples)
        treatments[identity]=treatment
        clips.append((identity,lines[identity]['text'],clip['profile'],clip['priority'],samples))
        require(sum(len(row[4]) for row in clips)<=MAX_CACHE,'speech cache','PCM exceeds 64 MiB')
    output=bytearray(b'SFEVOICE1')
    def text(value):
        encoded=value.encode('utf-8');require(len(encoded)<=65535,'speech text','encoded string too long')
        output.extend(struct.pack('<H',len(encoded)));output.extend(encoded)
    text(project['id']);output.extend(struct.pack('<III',project['revision'],project['base']['manifest'],project['base']['crc32']))
    output.extend(struct.pack('<H',len(profiles)))
    for identity,description in sorted(profiles.items()):text(identity);text(description)
    output.extend(struct.pack('<H',len(clips)))
    for identity,line,profile,priority,data in sorted(clips):
        text(identity);text(line);text(profile);output.extend(struct.pack('<BI',priority,len(data)//2));output.extend(data)
    output.extend(struct.pack('<I',zlib.crc32(output)))
    require(len(output)<=MAX_CACHE,'speech cache','cache exceeds 64 MiB')
    return bytes(output),dict(clips=len(clips),profiles=len(profiles),bytes=len(output),sample_rate=32000,
                             missing_dialogue=sorted(set(lines)-seen),treatments=dict(sorted(treatments.items())),scope='Offline cache preparation; no generation or playback occurs in this tool.')


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('project',type=Path);parser.add_argument('manifest',type=Path);parser.add_argument('output',type=Path)
    args=parser.parse_args()
    try:
        require(not args.output.exists(),'output','choose a new cache file')
        require(args.manifest.stat().st_size<=1024*1024,'manifest','exceeds 1 MiB')
        cache,report=compile_cache(load(args.project),json.loads(args.manifest.read_text(encoding='utf-8')),args.manifest.parent)
        with args.output.open('xb') as stream:stream.write(cache)
        print(json.dumps(report))
    except (OSError,ValueError,wave.Error,EOFError) as error:parser.exit(1,str(error)+'\n')


if __name__=='__main__':main()
