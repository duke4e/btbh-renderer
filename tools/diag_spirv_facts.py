"""SPIR-V facts of the main pass's model fragment shaders and their diagnostic cuts (branch diag/adreno-main-pass).

Usage: python -I tools/diag_spirv_facts.py SPIRV_DIS SHADER_DIR [--out FILE] [NAME.spv ...]

Disassembles each .spv with SPIRV_DIS (the vendored SPIRV-Tools' spirv-dis, built by
`cmake --build <build> --target spirv-dis`) and prints, per shader: its size in words, the instructions inside
functions, the functions, Function/Private variables (arrays with their element count), loops (OpLoopMerge),
selections, conditional branches, phis, loads and stores, the image operations by kind, discards (OpKill), the
outputs, and the access chains that index an array with a value that isn't a constant (dynamic indexing), by
storage class. Without names it reports the main pass's model fragment shaders and every _diag_ build beside them.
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
    for line in text.splitlines():
        line = line.strip()
        if not line or line.startswith(";"):
            continue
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
            f"dynamically indexed access chains by storage: {dynamic}"
        )
    text = "\n".join(lines)
    print(text)
    if args.out:
        Path(args.out).write_text(text + "\n", encoding="utf-8")


if __name__ == "__main__":
    sys.exit(main())
