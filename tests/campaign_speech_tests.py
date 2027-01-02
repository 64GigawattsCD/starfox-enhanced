"""Offline cache validation with tiny synthetic PCM; no playback/network."""
import copy
from pathlib import Path
import struct
import sys
import tempfile
import unittest
import wave
import zlib
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools/campaign'))
from campaign_project_tests import fixture
from speech_cache import compile_cache,pcm
from project import ProjectError


class SpeechCacheTests(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory();self.addCleanup(self.temp.cleanup);self.root=Path(self.temp.name)
        self.project=fixture();self.project['required_mechanics'].append('native-dialogue')
        self.project['dialogue']=[dict(id='formation',table='MESSAGES',index=1,text='STAY TOGETHER!')]
        self.manifest=dict(format_version=1,profiles=[dict(id='leader',description='Original brisk radio voice')],clips=[dict(dialogue='formation',profile='leader',file='line.wav',priority=2)])
        self.write()
    def write(self,channels=1,rate=32000,samples=(100,-101,32767,-32768)):
        with wave.open(str(self.root/'line.wav'),'wb') as output:
            output.setnchannels(channels);output.setsampwidth(2);output.setframerate(rate);output.writeframes(struct.pack('<'+'h'*len(samples),*samples))
    def test_deterministic_exact_text_and_identity_binding(self):
        data,report=compile_cache(self.project,self.manifest,self.root)
        self.assertEqual(data,compile_cache(self.project,self.manifest,self.root)[0]);self.assertEqual(report['missing_dialogue'],[])
        self.assertEqual(data[:9],b'SFEVOICE1');self.assertIn(b'STAY TOGETHER!',data)
        self.assertEqual(struct.unpack('<I',data[-4:])[0],zlib.crc32(data[:-4]))
        changed=copy.deepcopy(self.project);changed['dialogue'][0]['text']='NEW LINE'
        self.assertNotEqual(data,compile_cache(changed,self.manifest,self.root)[0])
        changed=copy.deepcopy(self.project);changed['revision']=2
        self.assertNotEqual(data,compile_cache(changed,self.manifest,self.root)[0])
    def test_canonical_order_and_missing_line_report(self):
        self.project['dialogue'].append(dict(id='missing',table='MESSAGES',index=2,text='LOOK OUT!'))
        self.manifest['profiles'].append(dict(id='backup',description='Distinct calm voice'))
        data,report=compile_cache(self.project,self.manifest,self.root);self.assertEqual(report['missing_dialogue'],['missing'])
        self.manifest['profiles'].reverse();self.assertEqual(data,compile_cache(self.project,self.manifest,self.root)[0])
    def test_downmix_and_format_rejection(self):
        self.write(2,samples=(32767,32767,-32768,-32768,100,-101))
        self.assertEqual(struct.unpack('<hhh',pcm(self.root/'line.wav')),(32767,-32768,0))
        self.write(rate=48000)
        with self.assertRaises(ProjectError):compile_cache(self.project,self.manifest,self.root)
        self.write(samples=())
        with self.assertRaises(ProjectError):compile_cache(self.project,self.manifest,self.root)
    def test_manifest_references_and_paths(self):
        for field,value in [('dialogue','missing'),('profile','missing'),('priority',4),('priority',True),('file','../line.wav'),('file','/line.wav'),('file','C:/line.wav'),('file','..\\line.wav')]:
            bad=copy.deepcopy(self.manifest);bad['clips'][0][field]=value
            with self.subTest(field=field,value=value),self.assertRaises(ProjectError):compile_cache(self.project,bad,self.root)
        for field in ('profiles','clips'):
            bad=copy.deepcopy(self.manifest);bad[field]*=2
            with self.assertRaises(ProjectError):compile_cache(self.project,bad,self.root)
    def test_truncated_and_excessive_declared_audio(self):
        path=self.root/'line.wav';valid=path.read_bytes();path.write_bytes(valid[:-2])
        with self.assertRaises(ProjectError):pcm(path)
        oversized=bytearray(valid);struct.pack_into('<I',oversized,40,32000*31*2);path.write_bytes(oversized)
        with self.assertRaises(ProjectError):pcm(path)


if __name__=='__main__':unittest.main()
