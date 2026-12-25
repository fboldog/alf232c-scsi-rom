// Label functions from a symbol file, then write every function as C.
// args: symbols.txt out.c     (symbols: "hexaddr name [comment]")
import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.*;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.SourceType;
import java.io.*;
import java.nio.file.*;
import java.util.*;
public class ExportC extends GhidraScript {
  public void run() throws Exception {
    String[] a = getScriptArgs();
    Map<Address,String> notes = new HashMap<>();
    List<String> lines = Files.readAllLines(Paths.get(a[0]));
    for (String l : lines) {
      if (l.isBlank() || l.startsWith("#") || l.startsWith("=")) continue;  // "=" is data
      String[] p = l.trim().split("\\s+", 3);
      Address ad = toAddr(Long.parseLong(p[0], 16));
      disassemble(ad);
      Function f = getFunctionAt(ad);
      if (f == null) f = createFunction(ad, p[1]);
      if (f != null) f.setName(p[1], SourceType.USER_DEFINED);
      if (p.length > 2) notes.put(ad, p[2]);
    }
    analyzeAll(currentProgram);
    DecompInterface d = new DecompInterface(); d.openProgram(currentProgram);
    try (PrintWriter w = new PrintWriter(a[1])) {
      for (Function f : currentProgram.getFunctionManager().getFunctions(true)) {
        DecompileResults r = d.decompileFunction(f, 120, monitor);
        w.printf("/* %s  %s%s */%n", f.getEntryPoint(), f.getName(),
                 notes.containsKey(f.getEntryPoint()) ? ": " + notes.get(f.getEntryPoint()) : "");
        w.println(r.decompileCompleted() ? r.getDecompiledFunction().getC() : "/* failed: " + r.getErrorMessage() + " */");
      }
    }
  }
}
