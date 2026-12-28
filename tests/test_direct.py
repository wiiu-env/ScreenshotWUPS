import tempfile, ssl, threading, unittest, subprocess, os, pathlib
from http.server import BaseHTTPRequestHandler, HTTPServer

ROOT = pathlib.Path(__file__).resolve().parents[1]
URL = 'https://discord.com/api/webhooks/123456789/mock_token-TEST'
class Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    def do_POST(self):
        payload = self.rfile.read(int(self.headers['Content-Length']))
        self.server.posts.append((self.path, self.headers, payload))
        self.server.peers.append(self.client_address)
        if len(self.server.posts)==1 and self.server.mode:
            mode=self.server.mode
            self.send_response(self.server.status)
            if mode=='split':
                self.send_header('Content-Length','6')
                self.end_headers()
                self.wfile.write(b'part')
                self.wfile.write(b'12')
                return
            if mode=='close':
                self.send_header('Connection','close')
            if mode=='chunked':
                self.close_connection=True
                self.send_header('Transfer-Encoding','chunked')
                self.end_headers()
                self.wfile.write(b'2\r\nOK\r\n0\r\n\r\n')
                return
            self.send_header('Content-Length','2')
            self.end_headers()
            self.wfile.write(b'OK')
            self.close_connection=self.close_connection or mode in ('close','silent') or self.server.status >= 300
            return
        self.send_response(self.server.status)
        self.send_header('Content-Length', '0')
        self.end_headers()
    def log_message(self, *args):
        pass

class Tests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.dir = pathlib.Path(cls.tmp.name)
        for name in ['discord.com','wrong.test','screenuploader.bakatrouble.me']:
            subprocess.run(['openssl','req','-newkey','rsa:2048','-nodes','-x509','-days','1',
                            '-subj','/CN='+name,'-addext','subjectAltName=DNS:'+name,
                            '-keyout',name+'.key','-out',name+'.pem'],cwd=cls.dir,check=True,stderr=subprocess.DEVNULL)
        cls.server = HTTPServer(('127.0.0.1',0),Handler)
        cls.ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        cls.ctx.load_cert_chain(cls.dir/'discord.com.pem',cls.dir/'discord.com.key')
        cls.server.socket = cls.ctx.wrap_socket(cls.server.socket, server_side=True)
        cls.thread = threading.Thread(target=cls.server.serve_forever,daemon=True)
        cls.thread.start()
    @classmethod
    def tearDownClass(cls):
        cls.server.shutdown()
        cls.server.server_close()
        cls.thread.join()
        cls.tmp.cleanup()
    def setUp(self):
        self.server.posts=[]
        self.server.peers=[]
        self.server.mode=None
        self.server.status=200
        self.seed = os.urandom(64)
        (self.dir/'seed.bin').write_bytes(self.seed)
    def upload(self,url=URL,data=b'sample',ext='jpg',screen='T',ca='discord.com.pem',stop='0',enabled='true'):
        (self.dir/'test.img').write_bytes(data)
        config = (ROOT/'sd/wiiu/screenshot-discord/config.example.ini').read_text().replace('PASTE_DISCORD_WEBHOOK_URL_HERE',url)
        (self.dir/'config.ini').write_text(config.replace('= true','= '+enabled).replace('\n','\r\n'),encoding='utf-8-sig')
        return int(subprocess.check_output([ROOT/'build/client',str(self.server.server_port),ca,ext,screen,stop,'seed.bin'],
                                          cwd=self.dir,timeout=8))
    def pair(self,mode,opts='',forward=False):
        self.server.mode=mode
        host='screenuploader.bakatrouble.me' if forward else 'discord.com'
        dest='12345678-abcd-4321-8888-123456789abc' if forward else URL
        self.ctx.load_cert_chain(self.dir/(host+'.pem'),self.dir/(host+'.key'))
        try:
            (self.dir/'config.ini').write_text('[server]\n'+opts+'\n[destinations]\ndefault = '+dest+'\n')
            image=os.urandom(65537)
            (self.dir/'test.img').write_bytes(image)
            result=subprocess.check_output([ROOT/'build/client',str(self.server.server_port),host+'.pem','jpg','P','0','seed.bin'],cwd=self.dir,timeout=10)
            self.assertEqual(len(self.server.posts),2)
            for post,label in zip(self.server.posts,['TV','GamePad']):
                self.assertIn(image,post[2])
                self.assertIn(label,post[0] if forward else post[2].split(b'\r\n\r\n')[0].decode())
            codes=list(map(int,result.split()))
            self.assertEqual(self.server.peers[0]==self.server.peers[1],bool(codes[3]))
            return codes
        finally:
            self.ctx.load_cert_chain(self.dir/'discord.com.pem',self.dir/'discord.com.key')
    def test_reuse_forward(self):
        self.assertEqual(self.pair('open',forward=True),[200,200,1,1,0,500])
    def test_split_reply(self):
        self.assertEqual(self.pair('split'),[200,200,1,1,0,500])
    def test_reuse_direct(self):
        self.assertEqual(self.pair('open'),[200,200,1,1,0,500])
    def test_declared_close(self):
        self.assertEqual(self.pair('close'),[200,200,0,0,0,500])
    def test_silent_close(self):
        self.assertEqual(self.pair('silent'),[200,200,1,0,1,500])
    def test_unsupported_framing(self):
        self.assertEqual(self.pair('chunked'),[200,200,0,0,0,500])
    def test_no_reuse_on_http_error(self):
        self.server.status=429
        self.assertEqual(self.pair('open'),[429,429,0,0,0,500])
    def test_controls(self):
        self.assertEqual(self.pair('close','reuse_connection = false\nforward_delay_ms = 1000'),[200,200,0,0,0,1000])
    def test_forward(self):
        dest = '12345678-abcd-4321-8888-123456789abc'
        host = 'screenuploader.bakatrouble.me'
        self.assertEqual(self.upload(url=dest), -6)
        self.assertFalse(self.server.posts)
        self.ctx.load_cert_chain(self.dir/(host+'.pem'),self.dir/(host+'.key'))
        try:
            for ext,label,screen,mime in [('jpg','TV','M','jpeg'), ('jpg','TV','T','jpeg'), ('png','GamePad','G','png')]:
                data=os.urandom(100000)
                self.assertEqual(self.upload(url=dest,ext=ext,screen=screen,data=data,ca=host+'.pem'),200)
                path,h,b=self.server.posts[-1]
                self.assertRegex(path, r'^/upload/'+dest+r'/[?]filename=[0-9]{16}-[A-F0-9]{32}[.]'+ext+'&caption=Wii%20U%20'+label+'$')
                self.assertEqual(h['Host'],host)
                self.assertEqual(h['Content-Type'],'image/'+mime)
                self.assertEqual(data,b)
            self.assertEqual(self.upload(url=dest,ext='bmp'),-1)
            self.assertEqual(len(self.server.posts),3)
        finally:
            self.ctx.load_cert_chain(self.dir/'discord.com.pem',self.dir/'discord.com.key')
    def test_upload(self):
        for ext,screen,label in [('jpg','M','TV'),('jpg','T','TV'),('png','G','GamePad'),('bmp','T','TV')]:
            data=os.urandom(200000)
            self.assertEqual(self.upload(data=data,ext=ext,screen=screen),200)
            path,h,b=self.server.posts[-1]
            self.assertEqual(path,URL[19:]+'?wait=true')
            self.assertEqual(h['Host'],'discord.com')
            self.assertIn(b'name="files[0]"',b)
            self.assertIn(f'filename="WiiU-{label}.{ext}"'.encode(),b)
            boundary=h['Content-Type'].split('boundary=')[1].encode()
            self.assertIn(b'\r\n\r\n'+data+b'\r\n--'+boundary+b'--\r\n',b)
            self.assertNotEqual(self.seed,(self.dir/'seed.bin').read_bytes())
    def test_untrusted(self):
        self.assertEqual(self.upload(ca='use-embedded-roots'),-6)
        self.assertFalse(self.server.posts)
    def test_hostname(self):
        self.ctx.load_cert_chain(self.dir/'wrong.test.pem',self.dir/'wrong.test.key')
        try:
            self.assertEqual(self.upload(ca='wrong.test.pem'),-6)
            self.assertFalse(self.server.posts)
        finally:
            self.ctx.load_cert_chain(self.dir/'discord.com.pem',self.dir/'discord.com.key')
    def test_config(self):
        for value in ['00000000-0000-0000-0000-000000000000',URL.replace('discord.com','evil.test'),URL+'?a=b',URL.replace('https','http')]:
            self.assertEqual(self.upload(url=value),-9)
        self.assertEqual(self.upload(enabled='false'),-9)
        self.assertEqual(self.upload(stop='1'),-9)
        self.assertFalse(self.server.posts)
    def test_failure(self):
        for status in [302,401,404,429,502]:
            self.server.status=status
            self.assertEqual(self.upload(),status)
        self.assertEqual(len(self.server.posts),5)
    def test_seed(self):
        for data in [bytes(64),os.urandom(12)]:
            (self.dir/'seed.bin').write_bytes(data)
            self.assertEqual(self.upload(),-2)
        self.assertFalse(self.server.posts)
    def test_size(self):
        for data in [b'',bytes(10485761)]:
            self.assertEqual(self.upload(data=data),-1)
        self.assertFalse(self.server.posts)
if __name__=='__main__':
    unittest.main(verbosity=2)
