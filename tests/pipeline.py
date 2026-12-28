"""Run production queue, worker and logging code with simulated Wii U calls."""
from pathlib import Path
import os, tempfile, subprocess
root=Path(__file__).resolve().parents[1]
net=(root/'src/discord.cpp').read_text()
fs=(root/'src/thread.cpp').read_text()
src=(root/'tests/pipeline_mock.inc').read_text()
src=src.replace('// BODY_UPLOAD',net[net.index('namespace Discord {'):net.index('void start()')].replace('"fs:/vol/external01/wiiu/screenshot-discord/"','"./"')+net[net.index('Item enqueue('):net.index('// Called after')]+'\n}\n')
src=src.replace('// BODY_FILES',fs[fs.index('namespace {'):fs.index('bool sendMessageToThread(')].replace('"fs:/vol/external01/wiiu/screenshot-discord/"','"./"'))
gpu=(root/'src/screenshot_utils.cpp').read_text()
mock=(root/'tests/nano_mock.inc').read_text()
src=src.replace('// TEST_ASYNC',mock.replace('// ASYNC_CODE',gpu[gpu.index('namespace {\nstruct NanoSlot'):gpu.index('bool takeScreenshot(')]))
with tempfile.TemporaryDirectory() as d:
    p=Path(d)/'run.cpp'
    p.write_text(src)
    subprocess.run(['g++',*(['-no-pie','-fsanitize=address,undefined','-fno-omit-frame-pointer'] if os.environ.get('CHECK_MEMORY') else []),'-pthread','-std=c++20','-O1','-Wall','-Wextra','-Wformat=2','-Werror','-Isrc',str(p),'src/endpoint.cpp','-o',d+'/run'],cwd=root,check=True)
    subprocess.run([d+'/run'],cwd=d,timeout=45,check=True)
