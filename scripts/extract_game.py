"""Local Xbox disc extraction and validation against the pinned upstream manifest.

XDVDFS layout follows FoxWorkshop/ShadowRecomp's xiso_file_system.cpp, based on
XboxDev/extract-xiso. No game content is included or downloaded by this script.
"""
import argparse
import hashlib
import os
from pathlib import Path, PurePosixPath
import re
import shutil
import struct
import tempfile
import xxhash

MAGIC = b"MICROSOFT*XBOX*MEDIA"
SECTOR = 2048
HEADER = 0x10000
XBE_SHA = "5b16d285d60542d70f9a1e7dc1590aed4d81a4cb87f920e17a5f10b67c07b42c"


def safe_name(name):
    return (bool(name) and name not in ('.', '..') and not name.endswith((' ', '.'))
            and not re.search(r'[<>:"/\\|?*\x00-\x1f]', name)
            and not re.fullmatch(r'(CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])(?:\..*)?', name, re.I))


def manifest(path):
    source = path.read_text(encoding='utf-8-sig')
    hashes_text = re.search(r'GameHashes\s*\[\s*\]\s*=\s*\{(.*?)\};', source, re.S)
    files_text = re.search(r'GameFiles\s*\[\s*\]\s*=\s*\{(.*?)\};', source, re.S)
    if not hashes_text or not files_text:
        raise ValueError('Unrecognized upstream game manifest')
    hashes = [int(x) for x in re.findall(r'(\d+)ULL\b', hashes_text.group(1))]
    entries = re.findall(r'\{\s*"([^"\\]+)"\s*,\s*(\d+)\s*\}', files_text.group(1))
    if not entries or sum(int(n) for _, n in entries) != len(hashes):
        raise ValueError('Inconsistent upstream game manifest')
    out = {}; i = 0
    for path, n in entries:
        parts = PurePosixPath(path).parts
        if not parts or any(not safe_name(x) for x in parts) or path.lower() in out:
            raise ValueError(f'Unsafe or duplicate manifest path: {path}')
        n = int(n)
        out[path.lower()] = (path, set(hashes[i:i+n])); i += n
    return out


class Disc:
    def __init__(self, stream):
        self.f = stream
        self.size = os.fstat(stream.fileno()).st_size
        if not 0 < self.size <= 10 * 1024**3:
            raise ValueError('Unsupported disc image size')
        self.base = None
        for base in (0, 0x18300000, 0x0FD90000, 0x02080000):
            if base+HEADER+28 <= self.size and self.read(base+HEADER,20)==MAGIC:
                self.base=base; break
        if self.base is None:
            for base in range(HEADER, self.size-HEADER-28, HEADER):
                if self.read(base+HEADER,20)==MAGIC:
                    self.base=base; break
        if self.base is None:
            raise ValueError('No Xbox XDVDFS volume found (Xbox ISO/XISO required)')
        sector, length = struct.unpack('<II', self.read(self.base+HEADER+20,8))
        self.files = {}; self.directories = set()
        self.walk(sector,length,'',0)

    def read(self, off, length):
        if off < 0 or length < 0 or off+length > self.size:
            raise ValueError('Invalid disc extent')
        self.f.seek(off)
        data = self.f.read(length)
        if len(data)!=length: raise ValueError('Truncated disc')
        return data

    def walk(self, sector, length, prefix, depth):
        if not length: return
        if depth>64 or length>32*1024**2 or len(self.files)>100000:
            raise ValueError('Excessive directory structure')
        loc=(sector,length)
        if loc in self.directories: raise ValueError('Repeated directory extent')
        self.directories.add(loc)
        table=self.read(self.base+sector*SECTOR,length)
        pending=[0]; seen=set()
        while pending:
            p=pending.pop()
            if p in seen: continue
            seen.add(p)
            if p+14>length: raise ValueError('Invalid directory entry')
            left,right,sector2,size2,flags,n=struct.unpack_from('<HHIIBB',table,p)
            if left==0xffff: continue
            if p+14+n>length: raise ValueError('Invalid name length')
            for child in (left,right):
                if child: pending.append(child*4)
            name=table[p+14:p+14+n].decode('latin-1')
            if not safe_name(name): raise ValueError(f'Unsafe disc name: {name!r}')
            path=prefix+name
            if flags&0x10: self.walk(sector2,size2,path+'/',depth+1)
            else:
                start=self.base+sector2*SECTOR
                if start+size2>self.size or path.lower() in self.files: raise ValueError('Invalid or duplicate file extent')
                self.files[path.lower()]=(start,size2)

    def chunks(self, name):
        start, size=self.files[name]
        self.f.seek(start)
        while size:
            chunk=self.f.read(min(2*1024**2,size))
            if not chunk: raise ValueError('Truncated file extent')
            size-=len(chunk); yield chunk


def check_xbe(chunks):
    h=hashlib.sha256()
    for chunk in chunks: h.update(chunk)
    if h.hexdigest()!=XBE_SHA:
        raise ValueError('Unsupported default.xbe revision; this port requires the pinned Xbox executable SHA-256 '+XBE_SHA)


def extract(iso, target, expected):
    if target.exists():
        # Never overwrite existing data. Validate every required file before reuse.
        for _, (name, hashes) in expected.items():
            p=target/name
            if not p.is_file() or p.is_symlink(): raise ValueError('Existing game folder is incomplete; move it aside before retrying')
            h=xxhash.xxh3_64()
            with p.open('rb') as f:
                for chunk in iter(lambda:f.read(2*1024**2),b''): h.update(chunk)
            if h.intdigest() not in hashes: raise ValueError('Existing game file differs: '+name)
        with (target/'default.xbe').open('rb') as f: check_xbe(iter(lambda:f.read(2*1024**2),b''))
        print('Existing local game data verified.'); return
    target.parent.mkdir(parents=True,exist_ok=True)
    with iso.open('rb') as stream:
        disc=Disc(stream)
        missing=set(expected)-set(disc.files)
        if missing: raise ValueError('Required game files missing: '+', '.join(sorted(missing)[:10]))
        check_xbe(disc.chunks('default.xbe'))
        temp=Path(tempfile.mkdtemp(prefix='game-extract-',dir=target.parent))
        try:
            for i,(key,(name,hashes)) in enumerate(expected.items(),1):
                path=temp/name; path.parent.mkdir(parents=True,exist_ok=True)
                h=xxhash.xxh3_64()
                with path.open('xb') as output:
                    for chunk in disc.chunks(key): h.update(chunk); output.write(chunk)
                if h.intdigest() not in hashes: raise ValueError('Game file hash mismatch: '+name)
                if i%250==0: print(f'{i}/{len(expected)} game files verified',flush=True)
            if target.exists(): raise ValueError('Output folder appeared during extraction')
            temp.rename(target)
        except BaseException:
            shutil.rmtree(temp,ignore_errors=True); raise
    print(f'{len(expected)} local game files verified and extracted to {target}')


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('iso',type=Path);p.add_argument('target',type=Path);p.add_argument('manifest',type=Path)
    a=p.parse_args(); extract(a.iso,a.target,manifest(a.manifest))
