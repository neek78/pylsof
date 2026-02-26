#define PY_SSIZE_T_CLEAN

#include <stdio.h>
#include <sys/types.h>
#include <Python.h>

#if defined(__linux__)
#include <sys/sysmacros.h> // for major() / minor()
#endif

#include "../include/lsof.h"

static void add_enum_value(PyObject* attrs, const char* name, int value) {
    PyObject* key = PyUnicode_FromString(name);
    PyObject* val = PyLong_FromLong(value);
    PyObject_SetItem(attrs, key, val);
    Py_DECREF(key);
    Py_DECREF(val);
}

static void create_enum(PyObject* module, const char* enum_name, PyObject* values) {
    // FIXME: check for errors!
    PyObject* name = PyUnicode_FromString(enum_name);
    PyObject* args = PyTuple_Pack(2, name, values);

    PyObject* enum_mod = PyImport_ImportModule("enum");
    PyObject* enum_type = PyObject_GetAttrString(enum_mod, "Enum");

    PyObject* sub_enum_type = PyObject_Call(enum_type, args, NULL);
    int ret = PyObject_SetAttr(module, name, sub_enum_type);

    Py_DECREF(name);
    Py_DECREF(args);
    Py_DECREF(enum_mod);
    Py_DECREF(enum_type);
    Py_DECREF(sub_enum_type);
}

static void build_enum_lsof_lock_mode(PyObject* module) {
    PyObject* attrs = PyDict_New();
    add_enum_value(attrs, "NONE", LSOF_LOCK_NONE);
    add_enum_value(attrs, "UNKNOWN", LSOF_LOCK_UNKNOWN);
    add_enum_value(attrs, "READ_PARTIAL", LSOF_LOCK_READ_PARTIAL);
    add_enum_value(attrs, "READ_FULL", LSOF_LOCK_READ_FULL);
    add_enum_value(attrs, "WRITE_PARTIAL", LSOF_LOCK_WRITE_PARTIAL);
    add_enum_value(attrs, "WRITE_FULL", LSOF_LOCK_WRITE_FULL);
    add_enum_value(attrs, "READ_WRITE", LSOF_LOCK_READ_WRITE);
    add_enum_value(attrs, "SOLARIS_NFS", LSOF_LOCK_SOLARIS_NFS);
    add_enum_value(attrs, "SCO_PARTIAL", LSOF_LOCK_SCO_PARTIAL);
    add_enum_value(attrs, "SCO_FULL", LSOF_LOCK_SCO_FULL);
    create_enum(module, "LockMode", attrs);
    Py_DECREF(attrs);
};

static void build_enum_lsof_fd_type(PyObject* module) {
    PyObject* attrs = PyDict_New();
    add_enum_value(attrs, "NUMERIC", LSOF_FD_NUMERIC);
    add_enum_value(attrs, "UNKNOWN", LSOF_FD_UNKNOWN);
    add_enum_value(attrs, "CWD", LSOF_FD_CWD);
    add_enum_value(attrs, "ERROR", LSOF_FD_ERROR);
    add_enum_value(attrs, "NOFD", LSOF_FD_NOFD);
    add_enum_value(attrs, "ROOT_DIR", LSOF_FD_ROOT_DIR);
    add_enum_value(attrs, "PARENT_DIR", LSOF_FD_PARENT_DIR);
    add_enum_value(attrs, "PARENT_TEXT", LSOF_FD_PROGRAM_TEXT);
    add_enum_value(attrs, "LIBRARY_TEXT", LSOF_FD_LIBRARY_TEXT);
    add_enum_value(attrs, "MEMORY", LSOF_FD_MEMORY);
    add_enum_value(attrs, "DELETED", LSOF_FD_DELETED);
    add_enum_value(attrs, "FILEPORT", LSOF_FD_FILEPORT);
    add_enum_value(attrs, "TASK_CWD", LSOF_FD_TASK_CWD);
    add_enum_value(attrs, "CTTY", LSOF_FD_CTTY);
    add_enum_value(attrs, "JAIL_DIR", LSOF_FD_JAIL_DIR);
    add_enum_value(attrs, "VIRtUAL_8086", LSOF_FD_VIRTUAL_8086);
    add_enum_value(attrs, "MERGE_386", LSOF_FD_MERGE_386);
    add_enum_value(attrs, "MMAP_DEVICE", LSOF_FD_MMAP_DEVICE);
    add_enum_value(attrs, "LIBRARY_REF", LSOF_FD_LIBRARY_REF);
    add_enum_value(attrs, "MMAP_UNKNOWN", LSOF_FD_MMAP_UNKNOWN);
    add_enum_value(attrs, "REGION_UNKNOWN", LSOF_FD_PREGION_UNKNOWN);
    create_enum(module, "FdType", attrs);
    Py_DECREF(attrs);
}

static void build_enums(PyObject* module) {
    build_enum_lsof_lock_mode(module);
    build_enum_lsof_fd_type(module);
}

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
        PyDict_SetItemString(file, "size", PyLong_FromUnsignedLongLong(f->size));
    };

    if(f->flags & LSOF_FILE_FLAG_OFFSET_VALID) {
        PyDict_SetItemString(file, "offset", PyLong_FromUnsignedLongLong(f->offset));
    };

    if(f->flags & LSOF_FILE_FLAG_NUM_LINKS_VALID) {
        PyDict_SetItemString(file, "num_links", PyLong_FromUnsignedLongLong(f->num_links));
    };

    if(f->flags & LSOF_FILE_FLAG_INODE_VALID) {
        PyDict_SetItemString(file, "inode", PyLong_FromUnsignedLongLong(f->inode));
    }
}

static void process_fd_type(struct lsof_file* f, PyObject* file) {
    // add the file type itself to the output
    PyDict_SetItemString(file, "fd_type", Py_BuildValue("i", f->fd_type));

    // now add all type specific fields
    switch(f->fd_type) {
        case LSOF_FD_NUMERIC:
            // fd_num is vaild
            PyDict_SetItemString(file, "fd_num", PyLong_FromUnsignedLongLong(f->fd_num));
            break;

        case LSOF_FD_UNKNOWN:
            PyDict_SetItemString(file, "file_type_num", PyLong_FromUnsignedLong(f->fd_num));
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
    PyObject* module = PyModule_Create(&lsof_module);
    build_enums(module);
    return module;
}
