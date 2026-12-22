// Ghidra 헤드리스 후처리 스크립트: 함수 목록, 디컴파일 C, 문자열 참조, 호출 관계를 내보낸다.
// 사용: tools/ghidra/run_ghidra.sh 참조. 인자: <출력 폴더>
//@category FT

import ghidra.app.decompiler.DecompInterface;
import ghidra.app.decompiler.DecompileOptions;
import ghidra.app.decompiler.DecompileResults;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.data.StringDataInstance;
import ghidra.program.model.listing.Data;
import ghidra.program.model.listing.DataIterator;
import ghidra.program.model.listing.Function;
import ghidra.program.model.listing.FunctionIterator;
import ghidra.program.model.symbol.Reference;
import ghidra.program.model.symbol.ReferenceIterator;

import java.io.File;
import java.io.FileOutputStream;
import java.io.OutputStreamWriter;
import java.io.PrintWriter;
import java.nio.charset.Charset;
import java.nio.charset.StandardCharsets;
import java.util.Set;
import java.util.TreeSet;

public class ExportAll extends GhidraScript {

    @Override
    protected void run() throws Exception {
        String[] args = getScriptArgs();
        File outDir = new File(args.length > 0 ? args[0] : "ghidra_out");
        outDir.mkdirs();
        Charset cp949 = Charset.forName("MS949");

        // 1) 문자열과 참조하는 함수
        try (PrintWriter w = writer(new File(outDir, "strings.tsv"))) {
            w.println("address\tvalue\treferenced_by");
            DataIterator it = currentProgram.getListing().getDefinedData(true);
            while (it.hasNext() && !monitor.isCancelled()) {
                Data d = it.next();
                if (!d.hasStringValue()) continue;
                String value;
                try {
                    byte[] raw = d.getBytes();
                    int n = 0;
                    while (n < raw.length && raw[n] != 0) n++;
                    value = new String(raw, 0, n, cp949);
                } catch (Exception e) {
                    value = StringDataInstance.getStringDataInstance(d).getStringValue();
                }
                Set<String> users = new TreeSet<>();
                ReferenceIterator refs = currentProgram.getReferenceManager().getReferencesTo(d.getAddress());
                while (refs.hasNext()) {
                    Reference r = refs.next();
                    Function f = getFunctionContaining(r.getFromAddress());
                    users.add(f != null ? f.getName() : r.getFromAddress().toString());
                }
                w.println(d.getAddress() + "\t" + value.replace("\t", "\\t").replace("\n", "\\n").replace("\r", "\\r")
                        + "\t" + String.join(",", users));
            }
        }

        // 2) 함수 목록과 호출 관계
        try (PrintWriter w = writer(new File(outDir, "functions.tsv"))) {
            w.println("address\tname\tsize\tcallers\tcallees");
            FunctionIterator fit = currentProgram.getFunctionManager().getFunctions(true);
            while (fit.hasNext() && !monitor.isCancelled()) {
                Function f = fit.next();
                Set<String> callers = new TreeSet<>();
                for (Function c : f.getCallingFunctions(monitor)) callers.add(c.getName());
                Set<String> callees = new TreeSet<>();
                for (Function c : f.getCalledFunctions(monitor)) callees.add(c.getName());
                w.println(f.getEntryPoint() + "\t" + f.getName() + "\t" + f.getBody().getNumAddresses()
                        + "\t" + String.join(",", callers) + "\t" + String.join(",", callees));
            }
        }

        // 3) 디컴파일 결과 (한 파일)
        DecompInterface dec = new DecompInterface();
        DecompileOptions opts = new DecompileOptions();
        dec.setOptions(opts);
        dec.openProgram(currentProgram);
        int ok = 0, fail = 0;
        try (PrintWriter w = writer(new File(outDir, "decompiled.c"))) {
            FunctionIterator fit = currentProgram.getFunctionManager().getFunctions(true);
            while (fit.hasNext() && !monitor.isCancelled()) {
                Function f = fit.next();
                if (f.isThunk() || f.isExternal()) continue;
                DecompileResults res = dec.decompileFunction(f, 120, monitor);
                w.println("// ==== " + f.getEntryPoint() + " " + f.getName());
                if (res != null && res.decompileCompleted()) {
                    w.println(res.getDecompiledFunction().getC());
                    ok++;
                } else {
                    w.println("// decompile failed: " + (res != null ? res.getErrorMessage() : "null"));
                    fail++;
                }
            }
        }
        dec.dispose();
        println("ExportAll: decompiled " + ok + " functions, failed " + fail + " -> " + outDir);
    }

    private PrintWriter writer(File f) throws Exception {
        return new PrintWriter(new OutputStreamWriter(new FileOutputStream(f), StandardCharsets.UTF_8));
    }
}
