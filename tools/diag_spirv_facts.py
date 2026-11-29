"""SPIR-V facts of the main pass's model fragment shaders and their diagnostic cuts (branch diag/adreno-main-pass).

Usage: python -I tools/diag_spirv_facts.py SPIRV_DIS SHADER_DIR [--out FILE] [NAME.spv ...]

Disassembles each .spv with SPIRV_DIS (the vendored SPIRV-Tools' spirv-dis, built by
`cmake --build <build> --target spirv-dis`) and prints, per shader: its size in words, the instructions inside
functions, the functions, Function/Private variables (arrays with their element count), loops (OpLoopMerge),
selections, conditional branches, phis, loads and stores, the image operations by kind, discards (OpKill), the
outputs, and the access chains that index an array with a value that isn't a constant (dynamic indexing), by
storage class. Without names it reports the main pass's model fragment shaders and every _diag_ build beside them.

Round 3 adds a static register-pressure proxy: the most 32-bit values live at once at any instruction (and the
same in vec4 registers, /4 rounded up). Liveness is the textbook backward data flow over the SPIR-V's own SSA
values in its own instruction order (phis used on their incoming edges); a vector counts its components, a
matrix its columns times rows; pointers, images, samplers and constants count nothing. It is not what the driver
allocates: the driver's compiler reorders, rematerialises, packs half-precision and spills on its own terms. It
only compares SPIR-V with SPIR-V.
"""
import argparse
import re
import subprocess
import sys
from collections import Counter
from pathlib import Path

IMAGE_OPS = (
    "OpImageSampleImplicitLod", "OpImageSampleExplicitLod", "OpImageSampleDrefImplicitLod",
    "OpImageSampleDrefExplicitLod", "OpImageGather", "OpImageDrefGather", "OpImageFetch",
    "OpImageQuerySize", "OpImageQuerySizeLod", "OpImageQueryLevels",
)


TERMINATORS = ("OpBranch", "OpBranchConditional", "OpSwitch", "OpReturn", "OpReturnValue", "OpKill",
               "OpUnreachable", "OpTerminateInvocation")


def type_scalars(types, int_constants, type_id, depth=0):
    """32-bit registers a value of this type takes (0 for pointers, images, samplers and anything opaque)."""
    op, rest = types.get(type_id, ("?", []))
    if depth > 8:
        return 0
    if op in ("OpTypeFloat", "OpTypeInt"):
        return 2 if rest and rest[0] == "64" else 1
    if op == "OpTypeBool":
        return 1
    if op == "OpTypeVector":
        return int(rest[1]) * type_scalars(types, int_constants, rest[0], depth + 1)
    if op == "OpTypeMatrix":
        return int(rest[1]) * type_scalars(types, int_constants, rest[0], depth + 1)
    if op == "OpTypeArray":
        return int_constants.get(rest[1], 0) * type_scalars(types, int_constants, rest[0], depth + 1)
    if op == "OpTypeStruct":
        return sum(type_scalars(types, int_constants, r, depth + 1) for r in rest)
    return 0


def max_live(lines, types, int_constants):
    """The most 32-bit SSA values live at once inside the module's functions (see the module's docstring)."""
    blocks = []  # [label, [(result, op, operands)]]
    results = {}  # local result id -> its scalars
    in_function = False
    for line in lines:
        m = re.match(r"(%\w+) = (Op\w+)(.*)", line)
        result, op, rest = (m.group(1), m.group(2), m.group(3).split()) if m else (None, line.split()[0], line.split()[1:])
        if op == "OpFunction":
            in_function = True
            continue
        if not in_function:
            continue
        if op == "OpFunctionEnd":
            in_function = False
            continue
        if op == "OpLabel":
            blocks.append([result, []])
            continue
        if op == "OpFunctionParameter" or not blocks:
            continue
        operands = [t for t in (rest[1:] if result else rest) if t.startswith("%")]
        if result and rest:
            results[result] = type_scalars(types, int_constants, rest[0])
        blocks[-1][1].append((result, op, operands, rest))
    local = {r for r, n in results.items() if n > 0}
    size = results
    succ, phi_defs, phi_uses, gen, kill = {}, {}, {}, {}, {}
    for label, body in blocks:
        succ[label] = []
        phi_defs[label] = set()
        g, k = set(), set()
        for result, op, operands, rest in body:
            if op == "OpPhi":
                if result in local:
                    phi_defs[label].add(result)
                pairs = rest[1:]
                for value, pred in zip(pairs[0::2], pairs[1::2]):
                    if value in local:
                        phi_uses.setdefault((pred, label), set()).add(value)
                continue
            for u in operands:
                if u in local and u not in k:
                    g.add(u)
            if result in local:
                k.add(result)
            if op == "OpBranch":
                succ[label] = [operands[0]]
            elif op == "OpBranchConditional":
                succ[label] = operands[1:3]
            elif op == "OpSwitch":
                succ[label] = [t for t in operands[1:]]
        gen[label], kill[label] = g, k | phi_defs[label]
    live_in = {label: set() for label, _ in blocks}
    live_out = {label: set() for label, _ in blocks}
    changed = True
    while changed:
        changed = False
        for label, _ in reversed(blocks):
            out = set()
            for s in succ[label]:
                out |= live_in.get(s, set()) - phi_defs.get(s, set())
                out |= phi_uses.get((label, s), set())
            new_in = gen[label] | (out - kill[label])
            if out != live_out[label] or new_in != live_in[label]:
                live_out[label], live_in[label], changed = out, new_in, True
    worst = 0
    for label, body in blocks:
        live = set(live_out[label])
        weight = sum(size[v] for v in live)
        worst = max(worst, weight)
        for result, op, operands, rest in reversed(body):
            if op == "OpPhi":
                continue
            if result in live:
                live.discard(result)
                weight -= size[result]
            for u in operands:
                if u in local and u not in live:
                    live.add(u)
                    weight += size[u]
            # (Here the operands are live and the result is about to be made: both take registers.)
            worst = max(worst, weight + (size[result] if result in local else 0))
        worst = max(worst, weight + sum(size[v] for v in phi_defs[label] - live))
    return worst


def fetch_batch(lines, types, int_constants):
    """The most texture-result values one basic block fetches (32-bit components of its sample, gather and fetch
    results summed): what a compiler that issues a block's fetches together, to hide their latency, holds at once.
    The diagnostic builds' keep-alive block (the branch on surface_variant == 0x7fffffff, never taken) is left out."""
    never = {i for i, v in int_constants.items() if v == 0x7fffffff}
    tests, skipped = set(), set()
    for line in lines:
        m = re.match(r"(%\w+) = (Op\w+)(.*)", line)
        if m and m.group(2) == "OpIEqual" and any(t in never for t in m.group(3).split()[1:]):
            tests.add(m.group(1))
        elif line.startswith("OpBranchConditional") and line.split()[1] in tests:
            skipped.add(line.split()[2])
    worst, current, in_function, label = 0, 0, False, None
    for line in lines:
        m = re.match(r"(%\w+) = (Op\w+)(.*)", line)
        op = m.group(2) if m else line.split()[0]
        if op == "OpFunction":
            in_function = True
        elif op == "OpFunctionEnd":
            in_function = False
        if not in_function:
            continue
        if op == "OpLabel":
            current, label = 0, m.group(1)
        elif m and label not in skipped and op.startswith("OpImage") and (
                "Sample" in op or "Gather" in op or op == "OpImageFetch"):
            current += type_scalars(types, int_constants, m.group(3).split()[0])
            worst = max(worst, current)
    return worst


def facts(dis, path):
    text = subprocess.run([str(dis), str(path), "--raw-id"], capture_output=True, text=True, check=True).stdout
    words = path.stat().st_size // 4
    types = {}
    constants = set()
    int_constants = {}
    variables = []
    in_function = False
    function_instructions = 0
    functions = 0
    ops = Counter()
    pointer_class = {}
    id_class = {}
    access = Counter()
    outputs = 0
    code = []
    for line in text.splitlines():
        line = line.strip()
        if not line or line.startswith(";"):
            continue
        code.append(line)
        m = re.match(r"(%\w+) = (Op\w+)(.*)", line)
        result, op, rest = (m.group(1), m.group(2), m.group(3).split()) if m else (None, line.split()[0], line.split()[1:])
        if op == "OpFunction":
            in_function = True
            functions += 1
        if in_function:
            function_instructions += 1
            ops[op] += 1
        if op == "OpFunctionEnd":
            in_function = False
        if op.startswith("OpType"):
            types[result] = (op, rest)
            if op == "OpTypePointer":
                pointer_class[result] = rest[0]
        elif op in ("OpConstant", "OpSpecConstant"):
            constants.add(result)
            if len(rest) >= 2 and types.get(rest[0], ("",))[0] == "OpTypeInt":
                int_constants[result] = int(rest[1])
        elif op in ("OpConstantComposite", "OpConstantNull", "OpConstantTrue", "OpConstantFalse"):
            constants.add(result)
        elif op == "OpVariable":
            storage = rest[1]
            id_class[result] = storage
            pointee = types.get(rest[0], (None, [None, None]))[1][1]
            variables.append((storage, describe(types, int_constants, pointee)))
            if storage == "Output":
                outputs += 1
        elif op in ("OpAccessChain", "OpInBoundsAccessChain") and in_function:
            base = rest[1]
            storage = id_class.get(base, "?")
            id_class[result] = storage
            dynamic = any(index not in constants for index in rest[2:])
            if dynamic:
                access[storage] += 1
    local = [(s, t) for s, t in variables if s in ("Function", "Private")]
    arrays = [(s, t) for s, t in local if "[" in t]
    return {
        "words": words,
        "function_instructions": function_instructions,
        "functions": functions,
        "local_variables": len(local),
        "local_arrays": arrays,
        "loops": ops["OpLoopMerge"],
        "selections": ops["OpSelectionMerge"],
        "conditional_branches": ops["OpBranchConditional"],
        "switches": ops["OpSwitch"],
        "phis": ops["OpPhi"],
        "loads": ops["OpLoad"],
        "stores": ops["OpStore"],
        "ext_inst": ops["OpExtInst"],
        "images": {op[len("OpImage"):]: ops[op] for op in IMAGE_OPS if ops[op]},
        "sampled_image_ops": sum(ops[op] for op in IMAGE_OPS if "Sample" in op or "Gather" in op),
        "kills": ops["OpKill"],
        "outputs": outputs,
        "dynamic_access": dict(access),
        "max_live": max_live(code, types, int_constants),
        "fetch_batch": fetch_batch(code, types, int_constants),
    }


def describe(types, int_constants, type_id, depth=0):
    if type_id is None or depth > 8:
        return "?"
    op, rest = types.get(type_id, ("?", []))
    if op == "OpTypeArray":
        return f"{describe(types, int_constants, rest[0], depth + 1)}[{int_constants.get(rest[1], '?')}]"
    if op == "OpTypeVector":
        return f"{describe(types, int_constants, rest[0], depth + 1)}{rest[1]}"
    if op == "OpTypeFloat":
        return f"float{rest[0]}"
    if op == "OpTypeInt":
        return ("int" if rest[1] == "1" else "uint") + rest[0]
    if op == "OpTypeBool":
        return "bool"
    if op == "OpTypeStruct":
        return "struct{" + ",".join(describe(types, int_constants, r, depth + 1) for r in rest) + "}"
    return op[len("OpType"):]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("spirv_dis")
    ap.add_argument("shader_dir")
    ap.add_argument("names", nargs="*")
    ap.add_argument("--out")
    args = ap.parse_args()
    folder = Path(args.shader_dir)
    names = args.names or sorted(
        p.name for p in folder.glob("production_model*2d_shadows*.frag.spv")
        if "_rc" not in p.name
    )
    lines = []
    for name in names:
        f = facts(args.spirv_dis, folder / name)
        arrays = ", ".join(f"{s} {t}" for s, t in f["local_arrays"]) or "none"
        images = ", ".join(f"{k} {v}" for k, v in f["images"].items())
        dynamic = ", ".join(f"{k} {v}" for k, v in sorted(f["dynamic_access"].items())) or "none"
        lines.append(
            f"{name}: {f['words']} words, {f['function_instructions']} instructions in {f['functions']} function(s); "
            f"Function/Private variables {f['local_variables']}, arrays: {arrays}; loops {f['loops']}, "
            f"selections {f['selections']}, conditional branches {f['conditional_branches']}, switches {f['switches']}, "
            f"phis {f['phis']}, loads {f['loads']}, stores {f['stores']}, ext inst {f['ext_inst']}; "
            f"image ops: {images} (sample/gather {f['sampled_image_ops']}); kills {f['kills']}; outputs {f['outputs']}; "
            f"dynamically indexed access chains by storage: {dynamic}; "
            f"max live 32-bit values {f['max_live']} (~{-(-f['max_live'] // 4)} vec4); "
            f"largest texture-result batch in one block {f['fetch_batch']} 32-bit values"
        )
    text = "\n".join(lines)
    print(text)
    if args.out:
        Path(args.out).write_text(text + "\n", encoding="utf-8")


if __name__ == "__main__":
    sys.exit(main())
