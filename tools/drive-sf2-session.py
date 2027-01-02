"""Drive the local SF2 module through bounded JSON lines, with no windows/audio.

Each line: {"frames": 120, "mask": "1000", "capture": "fresh.bmp"}.
Masks are hexadecimal SNES pad bits. Captures are optional. {"quit": true}
closes the module; this tool never writes battery saves or emulator states.
"""
import argparse,ctypes,json,struct,sys,zlib
from pathlib import Path
class Video(ctypes.Structure):
    _fields_=[('argb',ctypes.POINTER(ctypes.c_uint32)),('width',ctypes.c_uint),('height',ctypes.c_uint),
              ('stride_pixels',ctypes.c_uint),('frames',ctypes.c_uint64),('master_clock',ctypes.c_uint64)]
def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--module',type=Path,required=True);parser.add_argument('--rom',type=Path,required=True)
    args=parser.parse_args();lib=ctypes.CDLL(str(args.module.resolve()))
    lib.starfox_sf2_open.argtypes=[ctypes.c_void_p,ctypes.c_size_t,ctypes.c_void_p,ctypes.c_size_t]
    lib.starfox_sf2_step.argtypes=[ctypes.c_uint16,ctypes.c_uint16]
    lib.starfox_sf2_video.argtypes=[ctypes.POINTER(Video)]
    lib.starfox_sf2_audio.argtypes=[ctypes.c_void_p,ctypes.c_size_t];lib.starfox_sf2_audio.restype=ctypes.c_size_t
    lib.starfox_sf2_battery.argtypes=[ctypes.c_void_p,ctypes.c_size_t]
    if args.rom.stat().st_size!=1048576:raise ValueError('Expected the supported 1 MiB SF2 ROM')
    rom=args.rom.read_bytes();source=ctypes.create_string_buffer(rom)
    if lib.starfox_sf2_open(source,len(rom),None,0):raise RuntimeError('SF2 ROM rejected')
    audio=(ctypes.c_int16*8192)();battery=(ctypes.c_uint8*65536)();video=Video()
    print(json.dumps({'ready':True}),flush=True)
    try:
        for line in sys.stdin:
            request=json.loads(line)
            if request.get('quit'):break
            frames=request.get('frames',1);mask=int(request.get('mask','0'),16)
            if type(frames) is not int or not 1<=frames<=12000 or not 0<=mask<=65535:raise ValueError('Invalid bounded command')
            capture=Path(request['capture']) if request.get('capture') else None
            if capture and capture.exists():raise ValueError('Capture must use a fresh path')
            samples=0
            for _ in range(frames):
                if lib.starfox_sf2_step(mask,0):raise RuntimeError('SF2 step failed')
                samples+=lib.starfox_sf2_audio(audio,4096)
            if lib.starfox_sf2_video(ctypes.byref(video)) or lib.starfox_sf2_battery(battery,65536):raise RuntimeError('SF2 output failed')
            if video.width!=256 or video.height not in (224,239) or video.stride_pixels!=256:raise RuntimeError('Unexpected video shape')
            pixels=ctypes.string_at(video.argb,video.width*video.height*4)
            if capture:
                header=struct.pack('<2sIHHIIiiHHIIiiII',b'BM',54+len(pixels),0,0,54,40,256,-video.height,1,32,0,len(pixels),0,0,0,0)
                with capture.open('xb') as f:f.write(header);f.write(pixels)
            print(json.dumps(dict(frames=video.frames,clock=video.master_clock,video=f'{zlib.crc32(pixels):08x}',
                battery=f'{zlib.crc32(bytes(battery)):08x}',audio_frames=samples,capture=str(capture) if capture else None)),flush=True)
    finally:lib.starfox_sf2_close()
if __name__=='__main__':main()
