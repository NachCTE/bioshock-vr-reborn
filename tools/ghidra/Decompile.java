// Decompile functions and list their callers.
//     .\tools\ghidra-run.ps1 -Game bs1 tools\ghidra\Decompile.java 0x380350 [0x... ...]
//
// Arguments are RVAs, the form every patterns.h here stores (the exes relocate). Output
// goes to BVR_GHIDRA_OUT, outside the repo: a decompile is game-derived and is never
// committed. Every negative path prints something, so an empty section is never ambiguous.
// @category BioshockVR
import java.io.PrintWriter;
import java.util.TreeSet;

import ghidra.app.decompiler.DecompInterface;
import ghidra.app.decompiler.DecompileResults;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Function;
import ghidra.program.model.listing.Instruction;
import ghidra.program.model.symbol.Reference;

public class Decompile extends GhidraScript {
    private String at(Address a) {
        return String.format("+0x%X (0x%X)", a.subtract(currentProgram.getImageBase()), a.getOffset());
    }

    @Override
    public void run() throws Exception {
        String[] args = getScriptArgs();
        if (args.length == 0) throw new IllegalArgumentException("pass at least one RVA");
        // The database must be of the exe the game runs now, or every RVA below is stale.
        String want = System.getenv("BVR_GHIDRA_MD5");
        String have = currentProgram.getExecutableMD5();
        if (!have.equalsIgnoreCase(want)) {
            throw new IllegalStateException("database is of md5 " + have + ", the game's exe is " + want
                + ": a game update. Re-import with -Stage -Force");
        }

        DecompInterface dec = new DecompInterface();
        dec.openProgram(currentProgram);
        try (PrintWriter out = new PrintWriter(System.getenv("BVR_GHIDRA_OUT"), "UTF-8")) {
            out.println("# " + currentProgram.getName() + " md5 " + have + ", image base "
                + currentProgram.getImageBase());
            for (String arg : args) {
                Address a = currentProgram.getImageBase().add(Long.decode(arg));
                Function f = getFunctionContaining(a);
                out.println("\n==== " + at(a));
                if (f == null) { out.println("NO FUNCTION AT " + at(a)); continue; }
                Address entry = f.getEntryPoint();
                out.println("function " + f.getName() + " at " + at(entry));

                // The bytes a hook verifies before it writes.
                StringBuilder bytes = new StringBuilder();
                Instruction ins = getInstructionAt(entry);
                for (int i = 0; i < 8 && ins != null; i++, ins = ins.getNext()) {
                    for (byte b : ins.getBytes()) bytes.append(String.format("%02X ", b));
                }
                out.println("bytes " + (bytes.length() == 0 ? "NONE" : bytes));

                TreeSet<String> callers = new TreeSet<>();
                for (Reference r : getReferencesTo(entry)) {
                    Function c = getFunctionContaining(r.getFromAddress());
                    callers.add(r.getReferenceType() + " from " + at(r.getFromAddress())
                        + (c == null ? "" : " in " + c.getName()));
                }
                out.println("references to it: " + (callers.isEmpty() ? "NONE" : callers.size()));
                for (String c : callers) out.println("  " + c);

                DecompileResults r = dec.decompileFunction(f, 120, monitor);
                out.println(r.decompileCompleted() ? r.getDecompiledFunction().getC()
                    : "DECOMPILE FAILED: " + r.getErrorMessage());
            }
        } finally {
            dec.dispose();
        }
    }
}
