#define PY_SSIZE_T_CLEAN

#include <stdio.h>
#include <Python.h>
#include <sys/types.h>

#include "../include/lsof.h"

struct context {
    struct lsof_context* ctx;
};

static PyObject* context(PyObject *self, PyObject *args) {
    Py_INCREF(Py_None);
    return Py_None;
}

static PyObject* decode_dev(uint64_t dev) {
    PyObject* dict = PyDict_New();
    if(dict == NULL) {
        return NULL;
    }

    PyDict_SetItemString(dict, "major", Py_BuildValue("i", major(dev)));
    PyDict_SetItemString(dict, "minor", Py_BuildValue("i", minor(dev)));

    return dict;
}

static void process_flags(struct lsof_file* f, PyObject* file) {
    if(f->flags & LSOF_FILE_FLAG_DEV_VALID) {
        PyDict_SetItemString(file, "dev", decode_dev(f->dev));
    };

    if(f->flags & LSOF_FILE_FLAG_RDEV_VALID) {
        PyDict_SetItemString(file, "rdev", decode_dev(f->rdev));
    };

    if(f->flags & LSOF_FILE_FLAG_SIZE_VALID) {
        PyDict_SetItemString(file, "size", Py_BuildValue("K", f->size));
    };

    if(f->flags & LSOF_FILE_FLAG_OFFSET_VALID) {
        PyDict_SetItemString(file, "offset", Py_BuildValue("K", f->offset));
    };

    if(f->flags & LSOF_FILE_FLAG_NUM_LINKS_VALID) {
        PyDict_SetItemString(file, "num_links", Py_BuildValue("K", f->num_links));
    };

    if(f->flags & LSOF_FILE_FLAG_INODE_VALID) {
        PyDict_SetItemString(file, "inode", Py_BuildValue("K", f->inode));
    }
}

static void process_fd_type(struct lsof_file* f, PyObject* file) {
    // add the file type itself to the output
    PyDict_SetItemString(file, "fd_type", Py_BuildValue("i", f->fd_type));

    // now add all type specific fields
    switch(f->fd_type) {
        case LSOF_FD_NUMERIC:
            // fd_num is vaild
            PyDict_SetItemString(file, "fd_num", Py_BuildValue("K", f->fd_num));
            break;
        case LSOF_FD_UNKNOWN:
            PyDict_SetItemString(file, "file_type_num", Py_BuildValue("I", f->fd_num));
            break;

        case LSOF_FD_CWD:
        case LSOF_FD_ERROR:
        case LSOF_FD_NOFD:
        case LSOF_FD_ROOT_DIR:
        case LSOF_FD_PARENT_DIR:
        case LSOF_FD_PROGRAM_TEXT:
        case LSOF_FD_LIBRARY_TEXT:
        case LSOF_FD_MEMORY:
        case LSOF_FD_DELETED:
        case LSOF_FD_FILEPORT:
        case LSOF_FD_TASK_CWD:
        case LSOF_FD_CTTY:
        case LSOF_FD_JAIL_DIR:
        case LSOF_FD_VIRTUAL_8086:
        case LSOF_FD_MERGE_386:
        case LSOF_FD_MMAP_DEVICE:
        case LSOF_FD_LIBRARY_REF:
        case LSOF_FD_MMAP_UNKNOWN:
        case LSOF_FD_PREGION_UNKNOWN:
            break;
    };
}
static PyObject* build_one_file(struct lsof_file* f) {

    PyObject* fd = PyDict_New();
    if (fd == NULL) {
        return NULL;
    }
    
    process_flags(f, fd);
    process_fd_type(f, fd);

    if(f->name != NULL) {
        PyDict_SetItemString(fd, "name", Py_BuildValue("s", f->name));
    }

    PyDict_SetItemString(fd, "file_type", Py_BuildValue("i", f->file_type));
    PyDict_SetItemString(fd, "lock", Py_BuildValue("i", f->lock));
    PyDict_SetItemString(fd, "access", Py_BuildValue("i", f->access));

    return fd;
}

static PyObject* list_one_process(PyObject *self, PyObject *args) {
    PyObject* ret = NULL; 
    struct lsof_result *result = NULL;

    struct lsof_context* ctx = lsof_new();
    if (ctx == NULL) {
        PyErr_Format(PyExc_MemoryError, "failed to allocate a context");
        return NULL;
    }

    pid_t pid = getpid();

    enum lsof_error err = lsof_select_pid(ctx, pid, 0);
    if (err != LSOF_SUCCESS) {
        PyErr_Format(PyExc_RuntimeError, "lsof_select_pid_failed, err %d", err);
        goto out;
    }

    err = lsof_gather(ctx, &result);
    if (err != LSOF_SUCCESS) {
        PyErr_Format(PyExc_RuntimeError, "lsof_gather failed, err %d", err);
        goto out;
    }

    struct lsof_process* proc = &result->processes[0];

    ret = PyList_New(proc->num_files);

    for(int i = 0; i < proc->num_files; i++) {
        struct lsof_file* f = &proc->files[i];
        PyObject* fd = build_one_file(f);
        if (fd == NULL) {
            Py_DECREF(ret);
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
