// SPDX-License-Identifier: GPL-2.0-or-later
// Python bindings by Per Øyvind Karlsen
#define PY_SSIZE_T_CLEAN
#include <Python.h>
#include <cpuinfo.h>

/* Every call owns a descriptor. No borrowed Python objects survive the call. */
static int add_features(cpuinfo_t *cpu, PyObject *raw, PyObject *usable,
                        int first, int end)
{
    for (int id = first; id < end; ++id) {
        if (!cpuinfo_has_feature(cpu, id)) continue;
        const char *name = cpuinfo_string_of_feature(id);
        if (!name || name[0] == '[' || name[0] == '<') continue;
        PyObject *detail = PyUnicode_FromString(cpuinfo_string_of_feature_detail(id));
        if (!detail) return -1;
        int rc = PyDict_SetItemString(raw, name, detail);
        if (!rc && cpuinfo_can_use_feature(cpu, id))
            rc = PyDict_SetItemString(usable, name, detail);
        Py_DECREF(detail);
        if (rc < 0) return -1;
    }
    return 0;
}

static PyObject *snapshot(PyObject *module, PyObject *unused)
{
    cpuinfo_t *cpu = cpuinfo_new();
    if (!cpu) return PyErr_NoMemory();
    PyObject *result = NULL, *caches = NULL;
    PyObject *general = PyDict_New();
    PyObject *arch = PyDict_New();
    PyObject *usable = PyDict_New();
    if (!general || !arch || !usable) goto done;

    const cpuinfo_cache_t *info = cpuinfo_get_caches(cpu);
    const char *model = cpuinfo_get_model(cpu);
    if (!info || !model) {
        PyErr_NoMemory();
        goto done;
    }
    caches = PyTuple_New(info->count);
    if (!caches) goto done;
    for (int i = 0; i < info->count; i++) {
        const cpuinfo_cache_descriptor_t *d = &info->descriptors[i];
        PyObject *name = d->type == CPUINFO_CACHE_TYPE_TRACE
            ? PyUnicode_FromString("Instruction trace cache")
            : PyUnicode_FromFormat("L%d %s cache", d->level,
                                   cpuinfo_string_of_cache_type(d->type));
        if (!name) goto done;
        /* Pass the 64-bit value directly, not through variadic arguments
         * (notably on 32-bit guest ABIs). The Python tuple API is unchanged. */
        PyObject *bytes = PyLong_FromLongLong((long long)d->size * 1024);
        PyObject *entry = bytes ? PyTuple_Pack(2, name, bytes) : NULL;
        Py_XDECREF(bytes);
        Py_DECREF(name);
        if (!entry) goto done;
        PyTuple_SET_ITEM(caches, i, entry);
    }
    if (add_features(cpu, general, usable, CPUINFO_FEATURE_COMMON + 1,
                     CPUINFO_FEATURE_COMMON_MAX) < 0 ||
        add_features(cpu, arch, usable, cpuinfo_feature_architecture + 1,
                     cpuinfo_feature_architecture_max) < 0) goto done;
#if defined(__arm__)
    if (add_features(cpu, arch, usable, CPUINFO_FEATURE_ARM_CRYPTO_BEGIN + 1,
                     CPUINFO_FEATURE_ARM_CRYPTO_MAX) < 0) goto done;
#endif
    result = Py_BuildValue("(ssiiiiszzOOOO)",
        cpuinfo_string_of_vendor(cpuinfo_get_vendor(cpu)), model,
        cpuinfo_get_frequency(cpu), cpuinfo_get_socket(cpu),
        cpuinfo_get_cores(cpu), cpuinfo_get_threads(cpu),
        cpuinfo_get_architecture(), cpuinfo_get_isa_level(cpu),
        cpuinfo_get_microarchitecture(cpu),
        caches, general, arch, usable);
done:
    Py_XDECREF(caches);
    Py_XDECREF(general);
    Py_XDECREF(arch);
    Py_XDECREF(usable);
    cpuinfo_destroy(cpu);
    return result;
}

static PyMethodDef methods[] = {
    {"snapshot", snapshot, METH_NOARGS, "Read a fresh CPU descriptor."},
    {NULL, NULL, 0, NULL}
};

static PyModuleDef_Slot slots[] = {
#if PY_VERSION_HEX >= 0x030D0000 && (defined(__x86_64__) || defined(__i386__) || defined(__arm__) || defined(__aarch64__) || defined(__riscv) || defined(__loongarch__) || \
    (defined(__linux__) && (defined(__powerpc__) || defined(__mips__))))
    {Py_mod_gil, Py_MOD_GIL_NOT_USED},
#endif
    {0, NULL}
};

static struct PyModuleDef module = {
    PyModuleDef_HEAD_INIT,
    .m_name = "_cpuinfo_native",
    .m_methods = methods,
    .m_slots = slots,
};

PyMODINIT_FUNC PyInit__cpuinfo_native(void)
{
    return PyModuleDef_Init(&module);
}
