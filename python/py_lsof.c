#define PY_SSIZE_T_CLEAN

#include <stdio.h>
#include <Python.h>

#include "../include/lsof.h"

static PyObject* context(PyObject *self, PyObject *args) {
    struct lsof_context* ctx = lsof_new();
    if (ctx == nullptr) {
        // raise
    }

    Py_INCREF(Py_None);
    return Py_None;
}

static PyMethodDef lsof_methods[] = {
    {"context", context, METH_NOARGS, "create an lsof context."},
    {NULL, NULL, 0, NULL}
};

static struct PyModuleDef lsof_module = {
    PyModuleDef_HEAD_INIT,
    "lsof",
    "description.",
    -1,
    lsof_methods,
    NULL,
    NULL,
    NULL,
    NULL,
};

PyMODINIT_FUNC PyInit_lsof(void) {
  return PyModule_Create(&lsof_module);
}
