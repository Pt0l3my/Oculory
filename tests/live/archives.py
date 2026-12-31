"""Archives for tests/live/archive.cpp: python3 tests/live/archives.py DIR 7ZA. Needs pillow and 7-Zip's program for the
command line (npm's 7zip-bin has one for every system)."""
import io, pathlib, shutil, subprocess, sys, tempfile, zipfile
from PIL import Image

OUT = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else '/tmp/archives'); OUT.mkdir(parents=True, exist_ok=True)
def png(i):
    im = Image.new('RGBA', (48, 32 + i), (40 * i % 255, 90, 200 - 20 * i, 255)); im.putpixel((5, 5), (255, 0, 0, 0)); b = io.BytesIO(); im.save(b, 'PNG'); return b.getvalue()
FILES = {'frog.png': png(0), 'set one/Sad Frog (2).png': png(1), 'set one/deeper/pog.PNG': png(2), 'set two/gr\u00fcner Drache.png': png(3), 'a.png': png(4), 'z/\u6012\u308a.png': png(5), 'read me.txt': b'words ' * 500, '__MACOSX/set one/._frog.png': b'\0' * 82, '.hidden.png': b'x'}
for name, way in (('good_deflate.zip', zipfile.ZIP_DEFLATED), ('good_stored.zip', zipfile.ZIP_STORED)):
    with zipfile.ZipFile(OUT / name, 'w', way) as z:
        z.writestr('set one/', b'')
        for n, b in FILES.items(): z.writestr(n, b)
        z.comment = b'a note behind the list'
PROG = str(pathlib.Path(sys.argv[2]).resolve()) if len(sys.argv) > 2 else shutil.which('7za') or shutil.which('7z')
def seven(name, files, *how):   # as 7-Zip itself makes them
    with tempfile.TemporaryDirectory() as d:
        for n, b in files.items(): p = pathlib.Path(d) / n; p.parent.mkdir(parents=True, exist_ok=True); p.write_bytes(b)
        (OUT / name).unlink(missing_ok=True)
        subprocess.run([PROG, 'a', '-r', *how, str(OUT / name), '.'], cwd=d, check=True, stdout=subprocess.DEVNULL)
seven('good_default.7z', FILES)
seven('good_lzma.7z', FILES, '-m0=lzma', '-mx9')
seven('good_apart.7z', FILES, '-ms=off')
seven('good_bcj2.7z', FILES, '-m0=BCJ2', '-m1=LZMA', '-m2=LZMA', '-m3=LZMA', '-mb0:1', '-mb0s1:2', '-mb0s2:3')
seven('good_bcj.7z', FILES, '-m0=BCJ', '-m1=LZMA2')
seven('good_delta.7z', FILES, '-m0=Delta:4', '-m1=LZMA2')
seven('good_ppmd.7z', FILES, '-m0=PPMd')
seven('good_copy.7z', FILES, '-mx0')
seven('good_seven.zip', FILES, '-tzip')
seven('locked.7z', FILES, '-psweetroll')
seven('locked_names.7z', FILES, '-psweetroll', '-mhe=on')
seven('locked.zip', FILES, '-tzip', '-psweetroll')
seven('locked_aes.zip', FILES, '-tzip', '-psweetroll', '-mem=AES256')
seven('other_bzip2.7z', FILES, '-m0=BZip2')
seven('other_lzma.zip', FILES, '-tzip', '-mm=LZMA')
with zipfile.ZipFile(OUT / 'bomb.zip', 'w', zipfile.ZIP_DEFLATED) as z: z.writestr('big.png', b'\0' * (200 << 20))
seven('bomb.7z', {'big.png': b'\0' * (200 << 20)})
with zipfile.ZipFile(OUT / 'paths.zip', 'w') as z:
    for n in ('../../evil.png', 'C:\\Windows\\evil2.png', '/etc/evil3.png'): z.writestr(n, png(1))
print(len(list(OUT.iterdir())), 'archives in', OUT)
