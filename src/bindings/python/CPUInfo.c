// SPDX-License-Identifier: GPL-2.0-or-later
// Python bindings by Per Øyvind Karlsen
#define PY_SSIZE_T_CLEAN
#include <Python.h>
#include <cpuinfo.h>

/* Use the same ranges and OS checks for both snapshot types. Each call
 * owns its descriptor. No process-wide cache or borrowed Python references. */
static int add_range(cpuinfo_t *cpu, PyObject *details, PyObject *usable,
                     PyObject *blocked, int first, int end)
{
    for (int id = first; id < end; ++id) {
        if (cpu && !cpuinfo_has_feature(cpu, id)) continue;
        const char *name = cpuinfo_string_of_feature(id);
        if (!name || name[0] == '[' || name[0] == '<') continue;
        PyObject *key = PyUnicode_FromString(name);
        if (!key) return -1;
        int rc = 0;
        if (details) {
            PyObject *value = PyUnicode_FromString(cpuinfo_string_of_feature_detail(id));
            rc = value ? PyDict_SetItem(details, key, value) : -1;
            Py_XDECREF(value);
        }
        if (rc == 0) {
            const char *reason = cpu ? cpuinfo_feature_reason(cpu, id) : NULL;
            if (reason) {
                PyObject *value = PyUnicode_FromString(reason);
                rc = value ? PyDict_SetItem(blocked, key, value) : -1;
                Py_XDECREF(value);
            } else {
                rc = PySet_Add(usable, key);
            }
        }
        Py_DECREF(key);
        if (rc < 0) return -1;
    }
    return 0;
}

static int add_features(cpuinfo_t *cpu, PyObject *general, PyObject *arch,
                        PyObject *usable, PyObject *blocked)
{
    if (add_range(cpu, general, usable, blocked, CPUINFO_FEATURE_COMMON + 1,
                  CPUINFO_FEATURE_COMMON_MAX) < 0 ||
        add_range(cpu, arch, usable, blocked, cpuinfo_feature_architecture + 1,
                  cpuinfo_feature_architecture_max) < 0) return -1;
#ifdef __arm__
    if (add_range(cpu, arch, usable, blocked, CPUINFO_FEATURE_ARM_CRYPTO_BEGIN + 1,
                  CPUINFO_FEATURE_ARM_CRYPTO_MAX) < 0) return -1;
#endif
    return 0;
}

/* Only the vocabulary is static. Do not probe hardware on import. */
static PyObject *feature_names(PyObject *module, PyObject *unused)
{
    PyObject *names = PyFrozenSet_New(NULL);
    if (names && add_features(NULL, NULL, NULL, names, NULL) < 0) Py_CLEAR(names);
    return names;
}

static PyObject *capabilities(PyObject *module, PyObject *unused)
{
    cpuinfo_t *cpu = cpuinfo_new();
    if (!cpu) return PyErr_NoMemory();
    PyObject *usable = PyFrozenSet_New(NULL);
    PyObject *blocked = PyDict_New();
    PyObject *result = NULL;
    if (usable && blocked && add_features(cpu, NULL, NULL, usable, blocked) == 0)
        result = PyTuple_Pack(2, usable, blocked);
    Py_XDECREF(usable);
    Py_XDECREF(blocked);
    cpuinfo_destroy(cpu);
    return result;
}

static PyObject *snapshot(PyObject *module, PyObject *unused)
{
    cpuinfo_t *cpu = cpuinfo_new();
    if (!cpu) return PyErr_NoMemory();
    PyObject *result = NULL, *caches = NULL;
    PyObject *general = PyDict_New();
    PyObject *arch = PyDict_New();
    PyObject *usable = PyFrozenSet_New(NULL);
    PyObject *blocked = PyDict_New();
    PyObject *metadata = NULL;
    if (!general || !arch || !usable || !blocked) goto done;

    const cpuinfo_cache_t *info = cpuinfo_get_caches(cpu);
    const char *model = cpuinfo_get_model(cpu);
    if (!info || !model) {
        PyErr_NoMemory();
        goto done;
    }
    caches = PyTuple_New(info->count);
    metadata = PyTuple_New(info->count);
    if (!caches || !metadata) goto done;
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
        const cpuinfo_cache_detail_t *extra = cpuinfo_get_cache_detail(cpu, i);
        if (!extra) {
            PyErr_SetString(PyExc_RuntimeError, "inconsistent cache metadata");
            goto done;
        }
        PyObject *fields = Py_BuildValue("(isiiz)", d->level,
                                         cpuinfo_string_of_cache_type(d->type),
                                         extra->line_size, extra->ways,
                                         extra->shared_cpu_list);
        if (!fields) goto done;
        PyTuple_SET_ITEM(metadata, i, fields);
    }
    if (add_features(cpu, general, arch, usable, blocked) < 0) goto done;
    result = Py_BuildValue("(ssiiiiszzOOOOOO)",
        cpuinfo_string_of_vendor(cpuinfo_get_vendor(cpu)), model,
        cpuinfo_get_frequency(cpu), cpuinfo_get_socket(cpu),
        cpuinfo_get_cores(cpu), cpuinfo_get_threads(cpu),
        cpuinfo_get_architecture(), cpuinfo_get_isa_level(cpu),
        cpuinfo_get_microarchitecture(cpu),
        caches, general, arch, usable, blocked, metadata);
done:
    Py_XDECREF(metadata);
    Py_XDECREF(blocked);
    Py_XDECREF(caches);
    Py_XDECREF(general);
    Py_XDECREF(arch);
    Py_XDECREF(usable);
    cpuinfo_destroy(cpu);
    return result;
}

static PyMethodDef methods[] = {
    {"feature_names", feature_names, METH_NOARGS, "Names known on this target."},
    {"capabilities", capabilities, METH_NOARGS, "Probe usable and blocked flags only."},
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
