"""No network / no q3map2: failure recovery and verified downloader tests."""
import hashlib,io,json,tempfile,unittest,urllib.error,zipfile
from pathlib import Path
from unittest.mock import patch
import main

class Response(io.BytesIO):
    def __init__(self,b,status=200,range_value=''):
        super().__init__(b)
        self.status=status
        self.headers={'Content-Range':range_value}
    def getcode(self):return self.status

class CompilerDownloadRecovery(unittest.TestCase):
    def manifest(self,b):
        return {'archive_size_bytes':len(b),'archive_sha256':hashlib.sha256(b).hexdigest(),
                'release_url':'https://example.invalid/release'}

    def test_retry_after_http_504(self):
        archive_bytes=b'good\x00fake-zip-bytes'
        calls=[]
        def fake(req,timeout):
            calls.append(req)
            if len(calls)==1:raise urllib.error.HTTPError(req.full_url,504,'Gateway Time-out',None,None)
            return Response(archive_bytes)
        with tempfile.TemporaryDirectory() as d,patch.object(main.urllib.request,'urlopen',fake),patch.object(main.time,'sleep',lambda s:None):
            root=Path(d);archive=root/'archive.zip';partial=root/'archive.download'
            main._download_verified_archive('https://example.invalid/asset',partial,archive,self.manifest(archive_bytes))
            self.assertEqual(archive.read_bytes(),archive_bytes)
            self.assertFalse(partial.exists())
            self.assertEqual(len(calls),2)

    def test_resume_with_content_range(self):
        data=b'abcdef'*50
        with tempfile.TemporaryDirectory() as d:
            root=Path(d);archive=root/'archive.zip';partial=root/'archive.download'
            partial.write_bytes(data[:97])
            def fake(req,timeout):
                self.assertEqual(req.get_header('Range'),'bytes=97-')
                return Response(data[97:],206,'bytes 97-%d/%d'%(len(data)-1,len(data)))
            with patch.object(main.urllib.request,'urlopen',fake),patch.object(main.time,'sleep',lambda s:None):
                main._download_verified_archive('https://example.invalid/asset',partial,archive,self.manifest(data))
            self.assertEqual(archive.read_bytes(),data)
            self.assertFalse(partial.exists())

    def test_sha_mismatch_fails_closed(self):
        with tempfile.TemporaryDirectory() as d:
            root=Path(d);archive=root/'archive.zip';partial=root/'archive.download'
            with patch.object(main.urllib.request,'urlopen',lambda req,timeout:Response(b'EVIL')):
                with self.assertRaisesRegex(RuntimeError,'SHA256'):
                    main._download_verified_archive('https://example.invalid/asset',partial,archive,self.manifest(b'GOOD'))
            self.assertFalse(archive.exists())

    def test_zip_path_safety_in_recovery(self):
        with tempfile.TemporaryDirectory() as d:
            d=Path(d);zip_path=d/'unsafe.zip'
            with zipfile.ZipFile(zip_path,'w') as z:z.writestr('OVA_R-good/../../escape.map','x')
            with self.assertRaises(ValueError):main._load_recovery_folder(zip_path)

