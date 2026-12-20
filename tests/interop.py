"""Compare the C and Python wire codecs for every sealed Bento type."""
import ctypes
import itertools
from pathlib import Path
import subprocess
import sys

import pycyphal.dsdl as dsdl
import pydsdl as ds
from nunavut import LanguageContextBuilder

C = LanguageContextBuilder().set_target_language("c").create().get_target_language()

OUT = Path("build/interop").resolve()


def fixture(model, length, seq):
    if isinstance(model, ds.StructureType):
        return {f.name: fixture(f.data_type, length, seq) for f in model.fields}
    if isinstance(model, ds.ArrayType):
        count = model.capacity
        if isinstance(model, ds.VariableLengthArrayType):
            count = min(count, length)
        return [fixture(model.element_type, length, seq) for _ in range(count)]
    n = next(seq)
    if isinstance(model, ds.BooleanType):
        return bool(n % 2)
    if isinstance(model, ds.FloatType):
        return -n - 0.25
    if isinstance(model, ds.UnsignedIntegerType):
        return (1 << model.bit_length) - 1 - n % 127
    raise TypeError(model)


def c_name(model):
    return model.full_name.replace(".", "_") + "_%d_%d" % model.version


def initializer(model, value):
    """Emit designated C initializers independently of either wire encoder."""
    if isinstance(model, ds.StructureType):
        fields = [f".{C.filter_id(f.name)} = {initializer(f.data_type, value[f.name])}" for f in model.fields]
        return "{" + (", ".join(fields) or "0") + "}"
    if isinstance(model, ds.ArrayType):
        items = ", ".join(initializer(model.element_type, item) for item in value)
        if isinstance(model, ds.VariableLengthArrayType):
            return f"{{.count = {len(value)}, .elements = {{{items}}}}}"
        return "{" + items + "}"
    if isinstance(model, ds.UnsignedIntegerType):
        return f"{value}ULL"
    return str(value).lower()


def compile_c(models):
    # A thin C ABI keeps the generated struct layouts entirely on the C side.
    source = OUT / "codec.c"
    with source.open("w") as out:
        print('#include <bento/messages.h>', file=out)
        for model in models:
            t = c_name(model)
            init = initializer(model, fixture(model, sys.maxsize, itertools.count(1)))
            print(f"""
int emit_{t}(uint8_t *out, size_t capacity) {{
    const {t} value = {init};
    int err = {t}_serialize_(&value, out, &capacity);
    return err < 0 ? err : (int)capacity;
}}
_Static_assert({t}_SERIALIZATION_BUFFER_SIZE_BYTES_ == {model.bit_length_set.max // 8}, "{t}");
int check_{t}(const uint8_t *in, size_t size, uint8_t *out, size_t capacity) {{
    {t} value = {{0}};
    int err = {t}_deserialize_(&value, in, &size);
    if (err < 0) return err;
    err = {t}_serialize_(&value, out, &capacity);
    return err < 0 ? -1000 : (int)capacity;
}}
""", file=out)
    lib = OUT / "codec.so"
    subprocess.run(["cc", "-std=c11", "-shared", "-fPIC", "-Icore/include", "-Icore/generated",
                    str(source), "-o", str(lib)], check=True)
    return ctypes.CDLL(str(lib))


def encode(obj):
    return b"".join(dsdl.serialize(obj))


def check(model, library):
    cls = dsdl.get_class(model)
    codec = getattr(library, "check_" + c_name(model))
    codec.argtypes = [ctypes.c_char_p, ctypes.c_size_t, ctypes.c_void_p, ctypes.c_size_t]
    maximum = model.bit_length_set.max // 8
    buf = ctypes.create_string_buffer(max(1, maximum))

    def compare(data, expected=None, invalid=False):
        result = dsdl.deserialize(cls, [memoryview(data)])
        size = codec(data, len(data), buf, len(buf))
        context = (model.full_name, len(data), size)
        if invalid:
            assert result is None and -1000 < size < 0, context
            return
        assert result is not None and size >= 0, context
        wire = buf.raw[:size]
        assert wire == encode(result), context
        if expected is not None:
            assert wire == data, context
            decoded = dsdl.deserialize(cls, [memoryview(wire)])
            assert dsdl.to_builtin(decoded) == dsdl.to_builtin(expected), context

    vectors = []
    for length in (0, 1, sys.maxsize):
        obj = dsdl.update_from_builtin(cls(), fixture(model, length, itertools.count(1)))
        data = encode(obj)
        compare(data, obj)
        vectors.append(data)
    assert len(data) == maximum, model.full_name
    emit = getattr(library, "emit_" + c_name(model))
    emit.argtypes = [ctypes.c_void_p, ctypes.c_size_t]
    assert emit(buf, len(buf)) == maximum and buf.raw[:maximum] == data, model.full_name
    # Sealed types implicitly zero-extend missing bits and ignore excess bytes.
    for cut in range(maximum):
        compare(data[:cut])
    compare(data + b"\xff", None)
    # Each current variable-array owner has one direct count field. Locate its
    # first changed bit using the empty and singleton encodings (also unaligned).
    for field in model.fields:
        if isinstance(field.data_type, ds.VariableLengthArrayType):
            empty, one, _ = [int.from_bytes(v, "little") for v in vectors]
            diff = empty ^ one
            offset = (diff & -diff).bit_length() - 1
            for count in (field.data_type.capacity + 1, 255):
                bad = empty | (count << offset)
                compare(bad.to_bytes(len(vectors[0]), "little"), invalid=True)


def main():
    if not __debug__:
        raise RuntimeError("Run without Python optimization")
    OUT.mkdir(parents=True, exist_ok=True)
    package = dsdl.compile("protocol/dsdl/bento", output_directory=OUT)
    sys.path.insert(0, str(OUT))
    models = []
    for model in package.models:
        if isinstance(model, ds.ServiceType):
            models.extend([model.request_type, model.response_type])
        else:
            models.append(model)
    library = compile_c(models)
    for model in models:
        check(model, library)
    print(f"C/PyCyphal interoperability passed for {len(models)} wire types")


if __name__ == "__main__":
    main()
