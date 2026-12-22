// Ghidra 헤드리스 후처리 스크립트: 지정 주소에 함수가 없으면 만들고(대화상자 프로시저처럼 LAB_로만 남은 곳)
// 디컴파일 C를 한 파일에 적는다. 사용: tools/ghidra/decompile_at.sh ft2 <출력 파일> <주소...>
//@category FT

import ghidra.app.cmd.disassemble.DisassembleCommand;
import ghidra.app.decompiler.DecompInterface;
import ghidra.app.decompiler.DecompileOptions;
import ghidra.app.decompiler.DecompileResults;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.address.AddressSet;
import ghidra.program.model.listing.Function;

import java.io.File;
import java.io.FileOutputStream;
import java.io.OutputStreamWriter;
import java.io.PrintWriter;
import java.nio.charset.StandardCharsets;

public class DecompileAt extends GhidraScript {

    @Override
    protected void run() throws Exception {
        String[] args = getScriptArgs();
        if (args.length < 2) {
            println("args: <out file> <address...>");
            return;
        }
        DecompInterface dec = new DecompInterface();
        dec.setOptions(new DecompileOptions());
        dec.openProgram(currentProgram);
        try (PrintWriter w = new PrintWriter(new OutputStreamWriter(new FileOutputStream(new File(args[0])),
                StandardCharsets.UTF_8))) {
            for (int i = 1; i < args.length; i++) {
                Address a = toAddr(Long.parseLong(args[i].replace("0x", ""), 16));
                Function f = getFunctionAt(a);
                if (f == null) {
                    new DisassembleCommand(new AddressSet(a), null, true).applyTo(currentProgram, monitor);
                    f = createFunction(a, null);
                }
                if (f == null) {
                    w.println("// ==== " + a + " (함수를 만들 수 없음)\n");
                    continue;
                }
                DecompileResults r = dec.decompileFunction(f, 120, monitor);
                w.println("// ==== " + f.getEntryPoint() + " " + f.getName() + "\n");
                w.println(r.decompileCompleted() ? r.getDecompiledFunction().getC() : "// 실패: " + r.getErrorMessage());
                w.println();
            }
        }
        dec.dispose();
    }
}
