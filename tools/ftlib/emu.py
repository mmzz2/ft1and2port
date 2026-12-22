"""원본 exe의 함수를 unicorn으로 직접 실행하는 검증용 하네스.

참조 구현(rules.py)이 원본과 같은 결과를 내는지 비교하는 데 쓴다.
외부 API나 그래픽 함수는 stub()으로 막아서 즉시 반환하게 한다.
"""

from __future__ import annotations

import struct

import pefile
from unicorn import UC_ARCH_X86, UC_HOOK_CODE, UC_MODE_32, Uc
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EIP, UC_X86_REG_ESP

STACK = 0x10000000
RET = 0x20000000
HEAP = 0x30000000


class Exe:
    def __init__(self, path: str):
        pe = pefile.PE(path)
        self.base = pe.OPTIONAL_HEADER.ImageBase
        size = (pe.OPTIONAL_HEADER.SizeOfImage + 0xFFF) & ~0xFFF
        self.mu = Uc(UC_ARCH_X86, UC_MODE_32)
        self.mu.mem_map(self.base, size)
        for s in pe.sections:
            self.mu.mem_write(self.base + s.VirtualAddress, s.get_data())
        self.mu.mem_map(STACK, 0x20000)
        self.mu.mem_map(RET, 0x1000)
        self.mu.mem_write(RET, b"\xc3")
        self.mu.mem_map(HEAP, 0x100000)
        self.heap_top = HEAP
        self.stubs: dict[int, int] = {}
        self.mu.hook_add(UC_HOOK_CODE, self._hook)
        self.set_fpu_control_word(0x027F)

    def set_fpu_control_word(self, cw: int):
        """x87 제어 워드 설정. 실제 Win32 프로세스 기본값은 0x027F (53비트 정밀도, 예외 마스크).

        unicorn 초기값은 0이라 원본이 fldcw로 '복원'하는 순간 24비트 정밀도가 되어
        부동소수 결과가 실제 하드웨어와 달라진다 (애니메이션 보간 등).
        """
        code_at = RET + 0x10
        cw_at = RET + 0x100
        self.mu.mem_write(cw_at, struct.pack("<H", cw))
        code = b"\xd9\x2d" + struct.pack("<I", cw_at)  # fldcw word ptr [cw_at]
        self.mu.mem_write(code_at, code)
        self.mu.emu_start(code_at, code_at + len(code))

    # ------------------------------------------------------------ 메모리
    def mark(self) -> int:
        """현재 힙 위치. release()로 되돌려 임시 할당을 재사용한다."""
        return self.heap_top

    def release(self, mark: int):
        self.heap_top = mark

    def alloc(self, data: bytes) -> int:
        addr = self.heap_top
        self.mu.mem_write(addr, data)
        self.heap_top += (len(data) + 15) & ~15
        return addr

    def w32(self, addr: int, v: int):
        self.mu.mem_write(addr, struct.pack("<I", v & 0xFFFFFFFF))

    def r32(self, addr: int, signed=True) -> int:
        return struct.unpack("<i" if signed else "<I", bytes(self.mu.mem_read(addr, 4)))[0]

    def read(self, addr: int, n: int) -> bytes:
        return bytes(self.mu.mem_read(addr, n))

    # ------------------------------------------------------------ 호출
    def stub(self, addr: int, ret=0):
        """addr 함수가 호출되면 실행하지 않고 돌려준다 (cdecl).

        ret은 정수, 또는 Exe를 받아 정수를 돌려주는 함수 (stub 안에서 self.arg(i)로 인자 읽기).
        """
        self.stubs[addr] = ret

    def arg(self, i: int) -> int:
        """stub 안에서 i번째 인자 (0부터)."""
        esp = self.mu.reg_read(UC_X86_REG_ESP)
        return self.r32(esp + 4 + 4 * i)

    def _hook(self, mu, address, size, user):
        if address in self.stubs:
            ret = self.stubs[address]
            if callable(ret):
                ret = ret(self)
            mu.reg_write(UC_X86_REG_EAX, ret & 0xFFFFFFFF)
            esp = mu.reg_read(UC_X86_REG_ESP)
            ret_addr = struct.unpack("<I", bytes(mu.mem_read(esp, 4)))[0]
            mu.reg_write(UC_X86_REG_ESP, esp + 4)
            mu.reg_write(UC_X86_REG_EIP, ret_addr)

    def call(self, fn: int, *args: int, count: int = 10_000_000) -> int:
        """cdecl 호출. count는 실행할 최대 명령 수 (넘으면 조용히 멈추므로 결과를 확인할 것)."""
        sp = STACK + 0x18000
        for a in reversed(args):
            sp -= 4
            self.w32(sp, a)
        sp -= 4
        self.w32(sp, RET)
        self.mu.reg_write(UC_X86_REG_ESP, sp)
        self.mu.emu_start(fn, RET, count=count)
        if self.mu.reg_read(UC_X86_REG_EIP) != RET:
            raise RuntimeError(f"명령 수 한도({count})에 걸려 {fn:#x} 실행이 끝나지 않음")
        v = self.mu.reg_read(UC_X86_REG_EAX)
        return v - (1 << 32) if v >= 1 << 31 else v
