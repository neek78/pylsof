#define PY_SSIZE_T_CLEAN

#include <stdio.h>
#include <Python.h>

#include "../include/lsof.h"

static PyObject* version(PyObject *self, PyObject *args) {

  struct lsof_context* ctx = lsof_new();

  Py_INCREF(Py_None);
  return Py_None;
}

static PyMethodDef lsof_methods[] = {
  {
    "version",
    version,
    METH_NOARGS,
    "get lsof version.",
  },
  {NULL, NULL, 0, NULL},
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

PyMODINIT_FUNC PyInit_pylsof(void) {
  return PyModule_Create(&lsof_module);
}
