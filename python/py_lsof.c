#define PY_SSIZE_T_CLEAN

#include <stdio.h>
#include <Python.h>

#include "../include/lsof.h"

struct context {
    struct lsof_context* ctx;
};

static PyObject* context(PyObject *self, PyObject *args) {
    Py_INCREF(Py_None);
    return Py_None;
}

static PyObject* build_one_fd(struct lsof_file* f) {

    PyObject* fd = PyDict_New();
    if (fd == NULL) {
        return NULL;
    }
    
    PyObject* key = Py_BuildValue("s", "fd");
    PyObject* value = Py_BuildValue("i", f->fd_num);
    PyDict_SetItem(fd, key, value);

    return fd;
}

static PyObject* list_one_process(PyObject *self, PyObject *args) {
    PyObject* ret = NULL; 

    struct lsof_context* ctx = lsof_new();
    if (ctx == NULL) {
        PyErr_Format(PyExc_MemoryError, "failed to allocate a context");
        return NULL;
    }

    enum lsof_error err = lsof_select_pid(ctx, getpid(), 0);
    printf("select_pid %d\n", err);

    struct lsof_result *result = NULL;
    err = lsof_gather(ctx, &result);
    if (err != LSOF_SUCCESS) {
        PyErr_Format(PyExc_RuntimeError, "lsof_gather failed, err %d", err);
        goto out;
    }

    printf("num %ld %ld\n", result->num_processes, result->num_selections);
    struct lsof_process* proc = &result->processes[0];
    printf("cmd %s pid %d files %d\n", proc->command, proc->pid, proc->num_files);

    ret = PyList_New(proc->num_files);

    for(int i = 0; i < proc->num_files; i++) {
        struct lsof_file* f = &proc->files[i];
        PyObject* fd = build_one_fd(f);
        if (fd == NULL) {

            // FIXME: free ret
            ret = NULL;
            goto out;
        }
        PyList_SetItem(ret, i, fd);
    }

out:
    lsof_free_result(result);
    lsof_destroy(ctx);
    return ret;
}

static PyMethodDef lsof_methods[] = {
    {"context", context, METH_NOARGS, "create an lsof context."},
    {"list_one_process", list_one_process, METH_NOARGS, "list open files for one process."},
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
