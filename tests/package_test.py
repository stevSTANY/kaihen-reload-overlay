# SPDX-License-Identifier: GPL-2.0-only
# package_test.py PROGRAM ZIP: installs the release zip (and broken copies) into folders.
import os, shutil, subprocess, sys, tempfile, zipfile
program, release = sys.argv[1:3]
INSTALLED, CANCELLED, DAMAGED, SDCARD = range(4)
base = tempfile.mkdtemp()

def write(root, name, data):
    os.makedirs(os.path.dirname(f'{root}/{name}'), exist_ok=True)
    open(f'{root}/{name}', 'wb').write(data)
def tree(root):
    return {os.path.relpath(f'{d}/{f}', root): open(f'{d}/{f}', 'rb').read() for d, _, fs in os.walk(root) for f in fs}
OLD = {'kaihen/system.json': b'{"version":"0.9.0"}', 'kaihen/bin/hen/main': b'old hen', 'hbmenu.nro': b'old hbmenu',
       'kaihen/bin/hen/main.official': b'x', 'kaihen/plugins/a/a.nso': b'old a', 'kaihen/plugins/a/toolbox.json': b'mine',
       'kaihen/config/kaihen.ini': b'mine', 'kaihen/contents/1/romfs/f': b'mod', 'kaihen/bootstrap.bin': b'old'}
count = 0
def run(name, zip_path, expected, version='1.0.0', extra=(), prepare=None):
    global count
    count += 1
    root = f'{base}/{count}'
    for path, data in OLD.items(): write(root, path, data)
    if prepare: prepare(root)
    before = tree(root)
    got = int(subprocess.run([program, zip_path, version, root, *extra], capture_output=True, text=True, check=True).stdout)
    assert got == expected, (name, got)
    assert not os.path.exists(f'{root}/work'), name
    after = tree(root)
    if expected != INSTALLED: assert after == before, (name, 'changed')
    print('ok', name)
    return after
def edited(name, change):
    path = f'{base}/{name}.zip'
    with zipfile.ZipFile(release) as source, zipfile.ZipFile(path, 'w', zipfile.ZIP_DEFLATED, compresslevel=1) as out:
        files = {i.filename: source.read(i) for i in source.infolist()
                 if not i.is_dir() and ('kaihen/' in i.filename or i.filename == 'bootstrap.bin') and '/lib/' not in i.filename}
        change(files)
        for n, d in files.items(): out.writestr(n, d)
    return path

got = run('release', release, INSTALLED)
with zipfile.ZipFile(release) as z:
    want = {i.filename[7:]: z.read(i) for i in z.infolist() if i.filename.startswith('sdcard/kaihen/') and not i.is_dir()}
    want['kaihen/bootstrap.bin'] = want['kaihen/bin/bootstrap.bin'] = z.read('bootstrap.bin')
assert got == {**OLD, **want}
got = run('plugin settings stay', edited('plugins', lambda f: f.update({
    'sdcard/kaihen/plugins/a/a.nso': b'new a', 'sdcard/kaihen/plugins/a/toolbox.json': b'theirs',
    'sdcard/kaihen/plugins/a/flags/manual.flag': b'', 'sdcard/kaihen/plugins/b/b.nso': b'b',
    'sdcard/kaihen/plugins/b/toolbox.json': b'b', 'sdcard/kaihen/config/kaihen.ini': b'theirs'})), INSTALLED)
assert got['kaihen/plugins/a/a.nso'] == b'new a' and got['kaihen/plugins/a/toolbox.json'] == b'mine'
assert 'kaihen/plugins/a/flags/manual.flag' not in got and got['kaihen/plugins/b/toolbox.json'] == b'b'
assert got['kaihen/config/kaihen.ini'] == b'mine'
run('cancelled', release, CANCELLED, extra=['cancel'])
run('other version', release, DAMAGED, version='1.0.1')
run('no hen', edited('nohen', lambda f: f.pop('sdcard/kaihen/bin/hen/main')), DAMAGED)
run('no bootstrap', edited('noboot', lambda f: f.pop('bootstrap.bin')), DAMAGED)
run('path outside', edited('outside', lambda f: f.update({'sdcard/kaihen/../../evil': b'x'})), DAMAGED)
data = bytearray(open(release, 'rb').read())
open(f'{base}/cut.zip', 'wb').write(data[:len(data) // 2])
run('cut short', f'{base}/cut.zip', DAMAGED)
at = zipfile.ZipFile(release).getinfo('sdcard/kaihen/bin/hen/main').header_offset + 5000
data[at] ^= 0xff
open(f'{base}/flip.zip', 'wb').write(data)
run('flipped bit', f'{base}/flip.zip', DAMAGED)
# A folder that cannot be replaced, late in the list: everything goes back.
def block(root):
    os.makedirs(f'{root}/kaihen/lib')
    os.chmod(f'{root}/kaihen/lib', 0o555)
if os.getuid(): run('write failure', release, SDCARD, prepare=block)
else: print('skipped write failure: root')
subprocess.run(['chmod', '-R', 'u+w', base]); shutil.rmtree(base)
print('package ok')
