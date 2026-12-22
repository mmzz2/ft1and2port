"""읽기 전용 FAT16 리더: DOSBox 하드디스크 이미지(MBR + FAT16 파티션 1개, 또는 파티션만 있는 이미지).

엔진의 engine/core/fatimage.cpp와 같은 규칙으로 읽는다 (가져오기 판본 표 만들기·테스트 확인용).
"""
import struct


class Fat:
    def __init__(self, path):
        self.f = open(path, 'rb')
        s0 = self.read_at(0, 512)
        if s0[0x36:0x3B] == b'FAT16' or s0[0x36:0x39] == b'FAT':
            self.base = 0
        else:
            lba = struct.unpack_from('<I', s0, 446 + 8)[0]
            self.base = lba * 512
        bs = self.read_at(self.base, 512)
        self.bps, self.spc, self.rsv, self.nfat, self.nroot = struct.unpack_from('<HBHBH', bs, 11)
        self.fatsz = struct.unpack_from('<H', bs, 22)[0]
        self.fat_off = self.base + self.rsv * self.bps
        self.root_off = self.fat_off + self.nfat * self.fatsz * self.bps
        self.data_off = self.root_off + self.nroot * 32
        self.csize = self.spc * self.bps
        self.fat = self.read_at(self.fat_off, self.fatsz * self.bps)

    def read_at(self, off, n):
        self.f.seek(off)
        return self.f.read(n)

    def chain(self, c):
        out = []
        while 2 <= c < 0xFFF8:
            out.append(c)
            c = struct.unpack_from('<H', self.fat, c * 2)[0]
        return out

    def read_chain(self, c, size=None):
        data = b''.join(self.read_at(self.data_off + (x - 2) * self.csize, self.csize) for x in self.chain(c))
        return data if size is None else data[:size]

    def entries(self, raw):
        lfn = []
        for i in range(0, len(raw), 32):
            e = raw[i:i + 32]
            if e[0] == 0:
                break
            if e[0] == 0xE5:
                lfn = []
                continue
            if e[11] == 0x0F:
                part = e[1:11] + e[14:26] + e[28:32]
                lfn.insert(0, part.decode('utf-16le', 'replace').split('\x00')[0].replace('\uffff', ''))
                continue
            short = e[0:8].rstrip() + (b'.' + e[8:11].rstrip() if e[8:11].strip() else b'')
            name = ''.join(lfn) if lfn else short.decode('cp949', 'replace')
            lfn = []
            attr = e[11]
            if attr & 0x08:
                continue
            clus = struct.unpack_from('<H', e, 26)[0]
            size = struct.unpack_from('<I', e, 28)[0]
            if name in ('.', '..'):
                continue
            yield name, attr, clus, size

    def listdir(self, path):
        raw = self.read_at(self.root_off, self.nroot * 32)
        for part in [p for p in path.replace('\\', '/').split('/') if p]:
            for name, attr, clus, size in self.entries(raw):
                if name.lower() == part.lower() and attr & 0x10:
                    raw = self.read_chain(clus)
                    break
            else:
                raise FileNotFoundError(path)
        return list(self.entries(raw))

    def walk(self, path=''):
        """(경로, (클러스터, 크기)) 또는 폴더면 (경로, None)"""
        for name, attr, clus, size in self.listdir(path):
            p = (path + '/' + name) if path else name
            if attr & 0x10:
                yield p, None
                yield from self.walk(p)
            else:
                yield p, (clus, size)

    def read_file(self, info):
        clus, size = info
        return self.read_chain(clus, size) if size else b''
