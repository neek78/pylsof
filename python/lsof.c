
/* TODO
 * - avoid forking/blocking as properties
 * - exclude param
 * - select lnk objects smartly
 * - convert err return to str in exception messages
 * - create generic select_process
 */

//#define Py_REF_DEBUG
//#define Py_LIMITED_API 0x030d80000

#define PY_SSIZE_T_CLEAN
#include <Python.h>

#include <stdio.h>
#include <sys/types.h>

#if defined(__linux__)
#include <sys/sysmacros.h> // for major() / minor()
#endif

#include "../include/lsof.h"

typedef struct {
    PyObject_HEAD
    struct lsof_context* ctx;
} ContextObject;

struct ModuleState {
    PyObject* lsof_file_access_mode_enums;
    PyObject* lsof_lock_mode_enums;
    PyObject* lsof_file_type_enums;
    PyObject* lsof_fd_type_enums;
    PyObject* lsof_selection_type_enums;
};

static struct ModuleState* get_lsof_state(PyObject *module)
{
    struct ModuleState* s = PyModule_GetState(module);
    assert(s != NULL);
    return s;
}

static struct ModuleState* get_lsof_state_from_self(PyObject *self)
{
    PyTypeObject* type = Py_TYPE(self);
    assert(type);

    PyObject* module = PyType_GetModule(type);
    assert(module);

    return get_lsof_state(module);
}

// steal the item value and place it in dict[key]
void dict_steal_item(PyObject* dict, const char* key, PyObject* value) {
    if (value == NULL)
        return;
    PyDict_SetItemString(dict, key, value);
    Py_DECREF(value);
}

// put an optionally-NULL string in a dictionary, if it's not NULL
static void fill_str(PyObject* out, const char* key, const char* val) {
    assert(out != NULL);
    assert(key != NULL);
    if (val == NULL)
        return;

    PyObject* v = PyUnicode_FromString(val);
    if (v != NULL) {
        PyDict_SetItemString(out, key, v);
    }
    Py_XDECREF(v);
}

static PyObject* get_enum_value(PyObject* enum_list, int idx) {
    return PyList_GetItem(enum_list, idx);
}

static PyObject* get_file_access_mode(struct ModuleState* state, enum lsof_file_access_mode e) {
    return get_enum_value(state->lsof_file_access_mode_enums, e);
}

static PyObject* get_lock_mode_enum(struct ModuleState* state, enum lsof_lock_mode e) {
    return get_enum_value(state->lsof_lock_mode_enums, e);
}

static PyObject* get_file_type_enum(struct ModuleState* state, enum lsof_file_type e) {
    return get_enum_value(state->lsof_file_type_enums, e);
}

static PyObject* get_fd_type_enum(struct ModuleState* state, enum lsof_fd_type e) {
    return get_enum_value(state->lsof_fd_type_enums, e);
}

static PyObject* get_selection_enum(struct ModuleState* state, enum lsof_selection_type e) {
    return get_enum_value(state->lsof_selection_type_enums, e);
}

static int add_enum_value(PyObject* attrs, const char* name, int value) {
    PyObject* py_key = PyUnicode_FromString(name);
    PyObject* py_val = PyLong_FromLong(value);

    int ret = -1;
    if (py_key != NULL && py_val != NULL) {
        ret = 0;
        PyObject_SetItem(attrs, py_key, py_val);
    }

    Py_XDECREF(py_key);
    Py_XDECREF(py_val);
    return ret;
}

static PyObject* create_enum(PyObject* module, const char* enum_name, 
        PyObject* values, int max_enum_value)
{
    PyObject* ret = NULL;
    PyObject* name = NULL, *args = NULL, *enum_mod = NULL;
    PyObject* enum_type = NULL, *this_enum_type = NULL;

    name = PyUnicode_FromString(enum_name);
    args = PyTuple_Pack(2, name, values);
    enum_mod = PyImport_ImportModule("enum");

    if (name == NULL || args == NULL || enum_mod == NULL) {
        goto out;
    }

    enum_type = PyObject_GetAttrString(enum_mod, "Enum");
    if (enum_type == NULL) {
        goto out;
    }
    
    this_enum_type = PyObject_Call(enum_type, args, NULL);
    if (this_enum_type == NULL) {
        goto out;
    }

    // Ok, enum is built.. thwack it in the module.
    if (PyObject_SetAttr(module, name, this_enum_type) < 0) {
        goto out;
    }

    ret = PyList_New(max_enum_value + 1);
    if (ret == NULL) {
        PyErr_Format(PyExc_MemoryError, "failed to alloc enum reverse list for %s", enum_name); 
        goto out;
    }

    PyObject* key = NULL;
    PyObject* value = NULL;
    Py_ssize_t pos = 0;
    
    // now we've created the "forward enum", create a reverse one 
    // i.e. mapping into to enum value
    while (PyDict_Next(values, &pos, &key, &value)) {
        long idx = PyLong_AsLong(value);
        PyObject* e = PyObject_GetAttr(this_enum_type, key);

        //printf("reverse %ld %p %p dst %p\n", idx, e, reverse, reverse+idx);
        
        // python guarantees state objects are nulled out (which is what we're writing 
        // into so we can check we're not overwriting anything here. 
        //assert(reverse[idx] == NULL);
        //Py_INCREF(e);
        ////reverse[idx] = e;
        // FIXME: check item's not already set
        PyList_SetItem(ret, idx, e);
    }

out:
    Py_XDECREF(name);
    Py_XDECREF(args);
    Py_XDECREF(enum_mod);
    Py_XDECREF(enum_type);
    Py_XDECREF(this_enum_type);
    return ret;
}

static int build_enum_lsof_lock_mode(PyObject* module) 
{
    PyObject* attrs = PyDict_New();
    if (attrs == NULL) {
        PyErr_Format(PyExc_MemoryError, "failed to allocate for enum lsof_lock_type");
        return -1;
    }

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

    struct ModuleState* state = get_lsof_state(module);

    PyObject* reverse = create_enum(module, "LockMode", attrs, _LSOF_LOCK_MAX);
    state->lsof_lock_mode_enums = reverse;

    Py_DECREF(attrs);
    return reverse == NULL ? -1 : 0;
};

static int build_enum_lsof_fd_type(PyObject* module) 
{
    PyObject* attrs = PyDict_New();
    if (attrs == NULL) {
        PyErr_Format(PyExc_MemoryError, "failed to allocate for enum lsof_fd_type");
        return -1;
    }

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
    add_enum_value(attrs, "VIRTUAL_8086", LSOF_FD_VIRTUAL_8086);
    add_enum_value(attrs, "MERGE_386", LSOF_FD_MERGE_386);
    add_enum_value(attrs, "MMAP_DEVICE", LSOF_FD_MMAP_DEVICE);
    add_enum_value(attrs, "LIBRARY_REF", LSOF_FD_LIBRARY_REF);
    add_enum_value(attrs, "MMAP_UNKNOWN", LSOF_FD_MMAP_UNKNOWN);
    add_enum_value(attrs, "REGION_UNKNOWN", LSOF_FD_PREGION_UNKNOWN);

    struct ModuleState* state = get_lsof_state(module);
    PyObject* reverse = create_enum(module, "FdType", attrs, _LSOF_FD_MAX);
    state->lsof_fd_type_enums = reverse;

    Py_DECREF(attrs);
    return reverse == NULL ? -1 : 0;
}

static int build_enum_lsof_file_type(PyObject* module) 
{
    PyObject* attrs = PyDict_New();
    if (attrs == NULL) {
        PyErr_Format(PyExc_MemoryError, "failed to allocate for enum lsof_file_type");
        return -1;
    }

    add_enum_value(attrs, "NONE", LSOF_FILE_NONE);

    add_enum_value(attrs, "FIFO", LSOF_FILE_FIFO);
    add_enum_value(attrs, "CHAR", LSOF_FILE_CHAR);
    add_enum_value(attrs, "DIR", LSOF_FILE_DIR);
    add_enum_value(attrs, "BLOCK", LSOF_FILE_BLOCK);
    add_enum_value(attrs, "REG", LSOF_FILE_REGULAR);
    add_enum_value(attrs, "LINK", LSOF_FILE_LINK);
    add_enum_value(attrs, "SOCKET", LSOF_FILE_SOCKET);
    add_enum_value(attrs, "IPV4", LSOF_FILE_IPV4);
    add_enum_value(attrs, "IPV6", LSOF_FILE_IPV6);
    add_enum_value(attrs, "AX25", LSOF_FILE_AX25);
    add_enum_value(attrs, "INET", LSOF_FILE_INET);
    add_enum_value(attrs, "LINK_LEVEL_ACCESS", LSOF_FILE_LINK_LEVEL_ACCESS);
    add_enum_value(attrs, "ROUTE", LSOF_FILE_ROUTE);
    add_enum_value(attrs, "UNIX", LSOF_FILE_UNIX);
    add_enum_value(attrs, "X25", LSOF_FILE_X25);
    add_enum_value(attrs, "APPLETALK", LSOF_FILE_APPLETALK);
    add_enum_value(attrs, "NET_DRIVER", LSOF_FILE_NET_DRIVER);
    add_enum_value(attrs, "INTERNAL_KEY", LSOF_FILE_INTERNAL_KEY);
    add_enum_value(attrs, "FILE_SYSTEM", LSOF_FILE_SYSTEM);
    add_enum_value(attrs, "PPP", LSOF_FILE_PPP);
    add_enum_value(attrs, "IPX", LSOF_FILE_IPX);
    add_enum_value(attrs, "RAW", LSOF_FILE_RAW);
    add_enum_value(attrs, "RAW6", LSOF_FILE_RAW6);
    add_enum_value(attrs, "NETLINK", LSOF_FILE_NETLINK);
    add_enum_value(attrs, "PACKET", LSOF_FILE_PACKET);
    add_enum_value(attrs, "ICMP", LSOF_FILE_ICMP);

    add_enum_value(attrs, "PROC_AS", LSOF_FILE_PROC_AS);
    add_enum_value(attrs, "PROC_AUXV", LSOF_FILE_PROC_AUXV);
    add_enum_value(attrs, "PROC_CRED", LSOF_FILE_PROC_CRED);
    add_enum_value(attrs, "PROC_CTRL", LSOF_FILE_PROC_CTRL);
    add_enum_value(attrs, "PROC_CUR_PROC", LSOF_FILE_PROC_CUR_PROC);
    add_enum_value(attrs, "PROC_CWD", LSOF_FILE_PROC_CWD);
    add_enum_value(attrs, "PROC_DIR", LSOF_FILE_PROC_DIR);
    add_enum_value(attrs, "PROC_EXEC_TYPE", LSOF_FILE_PROC_EXEC_TYPE);
    add_enum_value(attrs, "PROC_FD", LSOF_FILE_PROC_FD);
    add_enum_value(attrs, "PROC_FD_DIR", LSOF_FILE_PROC_FD_DIR);
    add_enum_value(attrs, "PROC_FILE", LSOF_FILE_PROC_FILE);
    add_enum_value(attrs, "PROC_FP_REGS", LSOF_FILE_PROC_FP_REGS);
    add_enum_value(attrs, "PROC_PAGE_DATA", LSOF_FILE_PROC_PAGE_DATA);
    add_enum_value(attrs, "PROC_GROUP_NOTIFIER", LSOF_FILE_PROC_GROUP_NOTIFIER);
    add_enum_value(attrs, "PROC_LDT", LSOF_FILE_PROC_LDT);
    add_enum_value(attrs, "PROC_LPS_INFO", LSOF_FILE_PROC_LPS_INFO);
    add_enum_value(attrs, "PROC_LSTATUS", LSOF_FILE_PROC_LSTATUS);
    add_enum_value(attrs, "PROC_LUSAGE", LSOF_FILE_PROC_LUSAGE);
    add_enum_value(attrs, "PROC_LWP_iHWINDOWS", LSOF_FILE_PROC_LWP_GWINDOWS);
    add_enum_value(attrs, "PROC_CTL", LSOF_FILE_PROC_LWP_CTL);
    add_enum_value(attrs, "PROC_LWP_DIR", LSOF_FILE_PROC_LWP_DIR);
    add_enum_value(attrs, "PROC_LWP_SINFO", LSOF_FILE_PROC_LWP_SINFO);
    add_enum_value(attrs, "PROC_LWP_STATUS", LSOF_FILE_PROC_LWP_STATUS);
    add_enum_value(attrs, "PROC_LWP_USAGE", LSOF_FILE_PROC_LWP_USAGE);
    add_enum_value(attrs, "PROC_LWP_XREGS", LSOF_FILE_PROC_LWP_XREGS);
    add_enum_value(attrs, "PROC_MAP", LSOF_FILE_PROC_MAP);
    add_enum_value(attrs, "PROC_MAPS", LSOF_FILE_PROC_MAPS);
    add_enum_value(attrs, "PROC_MEMORY", LSOF_FILE_PROC_MEMORY);
    add_enum_value(attrs, "PROC_PROC_NOTIFIER", LSOF_FILE_PROC_PROC_NOTIFIER);
    add_enum_value(attrs, "PROC_OBJ", LSOF_FILE_PROC_OBJ);
    add_enum_value(attrs, "PROC_OBJ_DIR", LSOF_FILE_PROC_OBJ_DIR);
    add_enum_value(attrs, "PROC_LWP", LSOF_FILE_PROC_OLD_LWP);
    add_enum_value(attrs, "PROC_OLD_PID", LSOF_FILE_PROC_OLD_PID);
    add_enum_value(attrs, "PROC_OLD_PAG", LSOF_FILE_PROC_OLD_PAGE);
    add_enum_value(attrs, "PROC_REGS", LSOF_FILE_PROC_REGS);
    add_enum_value(attrs, "PROC_RMAP", LSOF_FILE_PROC_RMAP);
    add_enum_value(attrs, "PROC_ROOT", LSOF_FILE_PROC_ROOT);
    add_enum_value(attrs, "PROC_SIGACT", LSOF_FILE_PROC_SIGACT);
    add_enum_value(attrs, "PROC_PSINFO", LSOF_FILE_PROC_PSINFO);
    add_enum_value(attrs, "PROC_STATUS", LSOF_FILE_PROC_STATUS);
    add_enum_value(attrs, "PROC_USAGE", LSOF_FILE_PROC_USAGE);
    add_enum_value(attrs, "PROC_WATCH", LSOF_FILE_PROC_WATCH);
    add_enum_value(attrs, "PROC_XMAP", LSOF_FILE_PROC_XMAP);

    add_enum_value(attrs, "ANON_INODE", LSOF_FILE_ANON_INODE);
    add_enum_value(attrs, "DEL", LSOF_FILE_DEL);
    add_enum_value(attrs, "DOOR", LSOF_FILE_DOOR);
    add_enum_value(attrs, "KQUEUE", LSOF_FILE_KQUEUE);
    add_enum_value(attrs, "FSEVENTS", LSOF_FILE_FSEVENTS);
    add_enum_value(attrs, "EVENTFD", LSOF_FILE_EVENTFD);
    add_enum_value(attrs, "PROCDESC", LSOF_FILE_PROCDESC);
    add_enum_value(attrs, "MULTIPLEXED_BLOCK", LSOF_FILE_MULTIPLEXED_BLOCK);
    add_enum_value(attrs, "MULTIPLEXED_CHAR", LSOF_FILE_MULTIPLEXED_CHAR);
    add_enum_value(attrs, "UNKNOWN_DELETED", LSOF_FILE_UNKNOWN_DELETED);
    add_enum_value(attrs, "UNKNOWN_MEMORY", LSOF_FILE_UNKNOWN_MEMORY);
    add_enum_value(attrs, "UNKNOWN_FD", LSOF_FILE_UNKNOWN_FD);
    add_enum_value(attrs, "UNKNOWN_CWD", LSOF_FILE_UNKNOWN_CWD);
    add_enum_value(attrs, "UNKNOWN_ROOT_DIR", LSOF_FILE_UNKNOWN_ROOT_DIR);
    add_enum_value(attrs, "UNKNOWN_PROGRAM_TEXT", LSOF_FILE_UNKNOWN_PROGRAM_TEXT);
    add_enum_value(attrs, "UNKNOWN_STAT", LSOF_FILE_UNKNOWN_STAT);
    add_enum_value(attrs, "UNKNOWN_RAW", LSOF_FILE_UNKNOWN_RAW);
    add_enum_value(attrs, "UNKNOWN", LSOF_FILE_UNKNOWN);
    add_enum_value(attrs, "PIPE", LSOF_FILE_PIPE);
    add_enum_value(attrs, "PORT", LSOF_FILE_PORT);
    add_enum_value(attrs, "POSIX_", LSOF_FILE_POSIX_MQ);
    add_enum_value(attrs, "POSIX_", LSOF_FILE_POSIX_SEMA);
    add_enum_value(attrs, "POSIX_", LSOF_FILE_POSIX_SHM);
    add_enum_value(attrs, "SHM", LSOF_FILE_SHM);
    add_enum_value(attrs, "PTS", LSOF_FILE_PTS);
    add_enum_value(attrs, "SHARED_MEM_TRANSPORT", LSOF_FILE_SHARED_MEM_TRANSPORT);
    add_enum_value(attrs, "FILE_STREAM", LSOF_FILE_STREAM);
    add_enum_value(attrs, "STREAM_SOCKET", LSOF_FILE_STREAM_SOCKET);
    add_enum_value(attrs, "SCO_UNKNOWN", LSOF_FILE_SCO_UNKNOWN);
    add_enum_value(attrs, "SCO_SEMA", LSOF_FILE_SCO_SEMA);
    add_enum_value(attrs, "SCO_SHARED", LSOF_FILE_SCO_SHARED);
    add_enum_value(attrs, "NPOLICY", LSOF_FILE_NPOLICY);
    add_enum_value(attrs, "UNSUPPORTED", LSOF_FILE_UNSUPPORTED);

    add_enum_value(attrs, "VNODE_VNON", LSOF_FILE_VNODE_VNON);
    add_enum_value(attrs, "VNODE_VREG", LSOF_FILE_VNODE_VREG);
    add_enum_value(attrs, "VNODE_VDIR", LSOF_FILE_VNODE_VDIR);
    add_enum_value(attrs, "VNODE_VBLK", LSOF_FILE_VNODE_VBLK);
    add_enum_value(attrs, "VNODE_VCHR", LSOF_FILE_VNODE_VCHR);
    add_enum_value(attrs, "VNODE_VLNK", LSOF_FILE_VNODE_VLNK);
    add_enum_value(attrs, "VNODE_VSOCK", LSOF_FILE_VNODE_VSOCK);
    add_enum_value(attrs, "VNODE_VBAD", LSOF_FILE_VNODE_VBAD);
    add_enum_value(attrs, "VNODE_VMPC", LSOF_FILE_VNODE_VMPC);

    add_enum_value(attrs, "VNODE_VINFO", LSOF_FILE_VNODE_VFIFO);
    add_enum_value(attrs, "VNODE_VUNNAMED", LSOF_FILE_VNODE_VUNNAMED);
    add_enum_value(attrs, "VNODE_VDOOR", LSOF_FILE_VNODE_VDOOR);
    add_enum_value(attrs, "VNODE_VPORT", LSOF_FILE_VNODE_VPORT);

    struct ModuleState* state = get_lsof_state(module);

    PyObject* reverse = create_enum(module, "FileType", attrs, _LSOF_FILE_MAX);
    state->lsof_file_type_enums = reverse;

    Py_DECREF(attrs);
    return reverse == NULL ? -1 : 0;
};

static int build_enum_lsof_selection(PyObject* module) 
{
    PyObject* attrs = PyDict_New();
    if (attrs == NULL) {
        PyErr_Format(PyExc_MemoryError, "failed to allocate for enum lsof_selection");
        return -1;
    }

    add_enum_value(attrs, "COMMAND", LSOF_SELECTION_COMMAND);
    add_enum_value(attrs, "COMMAND_REGEX", LSOF_SELECTION_COMMAND_REGEX);
    add_enum_value(attrs, "PATH", LSOF_SELECTION_PATH);
    add_enum_value(attrs, "FILE_SYSTEM", LSOF_SELECTION_FILE_SYSTEM);
    add_enum_value(attrs, "NETWORK_ADDRESS", LSOF_SELECTION_NETWORK_ADDRESS);
    add_enum_value(attrs, "INTERNET", LSOF_SELECTION_INTERNET);
    add_enum_value(attrs, "PROTOCOL_STATE", LSOF_SELECTION_PROTOCOL_STATE);
    add_enum_value(attrs, "NFS", LSOF_SELECTION_NFS);
    add_enum_value(attrs, "PID", LSOF_SELECTION_PID);
    add_enum_value(attrs, "PGID", LSOF_SELECTION_PGID);
    add_enum_value(attrs, "UID", LSOF_SELECTION_UID);
    add_enum_value(attrs, "TASK", LSOF_SELECTION_TASK);
    add_enum_value(attrs, "SOLARISZONE", LSOF_SELECTION_SOLARIS_ZONE);
    add_enum_value(attrs, "SELINUX_CONTEXT", LSOF_SELECTION_SELINUX_CONTEXT);

    struct ModuleState* state = get_lsof_state(module);

    PyObject* reverse = create_enum(module, "Selection", attrs, _LSOF_SELECTION_MAX);
    state->lsof_selection_type_enums = reverse;

    Py_DECREF(attrs);
    return reverse == NULL ? -1 : 0;
};

static int build_enum_lsof_file_access_mode(PyObject* module) 
{
    PyObject* attrs = PyDict_New();
    if (attrs == NULL) {
        PyErr_Format(PyExc_MemoryError, "failed to allocate for enum lsof_file_access_mode");
        return 0;
    }

    add_enum_value(attrs, "NONE", LSOF_FILE_ACCESS_NONE);
    add_enum_value(attrs, "READ", LSOF_FILE_ACCESS_READ);
    add_enum_value(attrs, "WRITE", LSOF_FILE_ACCESS_WRITE);
    add_enum_value(attrs, "READ_WRITE", LSOF_FILE_ACCESS_READ_WRITE);

    struct ModuleState* state = get_lsof_state(module);

    PyObject* reverse = create_enum(module, "FileAccessMode", attrs, _LSOF_FILE_MAX);
    state->lsof_file_access_mode_enums = reverse;

    Py_DECREF(attrs);
    return reverse == NULL ? -1 : 0;
};

static int build_enums(PyObject* module)
{
    return
        build_enum_lsof_lock_mode(module) == 0 && 
        build_enum_lsof_fd_type(module) == 0 &&
        build_enum_lsof_selection(module) == 0 &&
        build_enum_lsof_file_type(module) == 0 &&
        build_enum_lsof_file_access_mode(module) == 0;
}

static PyObject* decode_dev(uint64_t dev) 
{
    PyObject* dict = PyDict_New();
    if(dict == NULL) {
        PyErr_Format(PyExc_MemoryError, "failed to allocate dict for decode_dev");
        return NULL;
    }

    dict_steal_item(dict, "major", PyLong_FromUnsignedLong(major(dev)));
    dict_steal_item(dict, "minor", PyLong_FromUnsignedLong(minor(dev)));
    return dict;
}

static void process_flags(struct lsof_file* f, PyObject* file) 
{
    if(f->flags & LSOF_FILE_FLAG_DEV_VALID) {
        dict_steal_item(file, "dev", decode_dev(f->dev));
    };

    if(f->flags & LSOF_FILE_FLAG_RDEV_VALID) {
        dict_steal_item(file, "rdev", decode_dev(f->rdev));
    };

    if(f->flags & LSOF_FILE_FLAG_SIZE_VALID) {
        dict_steal_item(file, "size", PyLong_FromUnsignedLongLong(f->size));
    };

    if(f->flags & LSOF_FILE_FLAG_OFFSET_VALID) {
        dict_steal_item(file, "offset", PyLong_FromUnsignedLongLong(f->offset));
    };

    if(f->flags & LSOF_FILE_FLAG_NUM_LINKS_VALID) {
        dict_steal_item(file, "num_links", PyLong_FromUnsignedLongLong(f->num_links));
    };

    if(f->flags & LSOF_FILE_FLAG_INODE_VALID) {
        dict_steal_item(file, "inode", PyLong_FromUnsignedLongLong(f->inode));
    }
}

static void process_fd_type(struct ModuleState* state, struct lsof_file* f, PyObject* file)
{
    assert(file);
    // add the file type itself to the output
    PyDict_SetItemString(file, "fd_type", get_fd_type_enum(state, f->fd_type));

    // now add type specific fields
    switch(f->fd_type) {
        case LSOF_FD_NUMERIC:
            // fd_num is vaild
            dict_steal_item(file, "fd_num", PyLong_FromUnsignedLongLong(f->fd_num));
            break;

        case LSOF_FD_UNKNOWN:
            // unknown file type - unknown_file_type_number should be populated
            dict_steal_item(file, "unknown_file_type_number", 
                    PyLong_FromUnsignedLong(f->unknown_file_type_number));
            break;

        default:
            break;
    };
}

static PyObject* build_one_file(struct ModuleState* state, struct lsof_file* f) 
{
    PyObject* fd = PyDict_New();
    if (fd == NULL) {
        PyErr_Format(PyExc_MemoryError, "failed to allocate dict in build_one_file()");
        return NULL;
    }
    
    process_flags(f, fd);
    process_fd_type(state, f, fd);

    fill_str(fd, "name", f->name);

    PyDict_SetItemString(fd, "file_type", get_file_type_enum(state, f->file_type));
    PyDict_SetItemString(fd, "lock", get_lock_mode_enum(state, f->lock));
    PyDict_SetItemString(fd, "access", get_file_access_mode(state, f->access));

    return fd;
}

static void fill_process_particulars(struct lsof_process* proc, PyObject* out)
{
    fill_str(out, "command", proc->command);
    fill_str(out, "task_cmd", proc->task_cmd);
    fill_str(out, "solaris_zone", proc->solaris_zone);
    fill_str(out, "selinux_context", proc->selinux_context);
    dict_steal_item(out, "pid", PyLong_FromUnsignedLong(proc->pid));
    dict_steal_item(out, "tid", PyLong_FromUnsignedLong(proc->tid));
    dict_steal_item(out, "pgid", PyLong_FromUnsignedLong(proc->pgid));
    dict_steal_item(out, "ppid", PyLong_FromUnsignedLong(proc->ppid));
    dict_steal_item(out, "uid", PyLong_FromUnsignedLong(proc->uid));
}

static PyObject* build_process(struct ModuleState* state, struct lsof_process* proc) 
{
    PyObject* ret = PyDict_New();
    PyObject* file_list = PyList_New(proc->num_files);

    if(ret == NULL || file_list == NULL) {
        Py_XDECREF(ret);
        Py_XDECREF(file_list);
        PyErr_Format(PyExc_MemoryError, "failed to allocate in build_process");
        return NULL;
    }

    fill_process_particulars(proc, ret);

    for(unsigned int i = 0; i < proc->num_files; i++) {
        assert(ret != NULL);
        struct lsof_file* f = &proc->files[i];
        PyObject* fd = build_one_file(state, f);
        if (fd == NULL) {
            Py_CLEAR(file_list);
            Py_CLEAR(ret);
            return NULL;
        }
        PyList_SetItem(file_list, i, fd);
    }

    PyDict_SetItemString(ret, "files", file_list);
    return ret;
}

static PyObject* grind_processes(struct ModuleState* state, struct lsof_result* result) 
{
    assert(result);

    PyObject* ret = PyList_New(result->num_processes);
    if (ret == NULL) {
        PyErr_Format(PyExc_MemoryError, "failed to allocate list in grind_results");
        return NULL;
    }

    for (unsigned int i = 0; i < result->num_processes; i++) {
        struct lsof_process* proc = &result->processes[i];

        PyObject* proc_dict = build_process(state, proc);

        if(proc_dict == NULL) {
            Py_CLEAR(ret);
            return NULL;
        }

        PyList_SetItem(ret, i, proc_dict);
    }

    return ret;
}

static PyObject* build_selection(struct ModuleState* state, const struct lsof_selection* sel) 
{
    PyObject* ret = PyDict_New();
    if (ret == NULL) {
        PyErr_Format(PyExc_MemoryError, "failed to allocate dict in build_selection");
        return NULL;
    }

    PyDict_SetItemString(ret, "found", sel->found == 0 ? Py_False : Py_True);
    PyDict_SetItemString(ret, "type", get_selection_enum(state, sel->type));

    switch(sel->type) {
        case LSOF_SELECTION_COMMAND:
            fill_str(ret, "command", sel->string); break;
        case LSOF_SELECTION_COMMAND_REGEX:
            fill_str(ret, "command_regex", sel->string); break;
        case LSOF_SELECTION_PID:
            dict_steal_item(ret, "pid", PyLong_FromUnsignedLongLong(sel->integer)); break;
        case LSOF_SELECTION_PGID:
            dict_steal_item(ret, "pgid", PyLong_FromUnsignedLongLong(sel->integer)); break;
        case LSOF_SELECTION_UID:
            dict_steal_item(ret, "uid", PyLong_FromUnsignedLongLong(sel->integer)); break;
            break;
        case LSOF_SELECTION_PATH:
        case LSOF_SELECTION_FILE_SYSTEM:
        case LSOF_SELECTION_NETWORK_ADDRESS:
        case LSOF_SELECTION_PROTOCOL_STATE:
        case LSOF_SELECTION_INTERNET:
        case LSOF_SELECTION_NFS:
        case LSOF_SELECTION_TASK:
        case LSOF_SELECTION_SOLARIS_ZONE:
        case LSOF_SELECTION_SELINUX_CONTEXT:
            // These types don't appear to be implemented yet
            break;
    };
    return ret;
}

static PyObject* grind_selections(struct ModuleState* state, struct lsof_result* result) 
{
    assert(result);

    PyObject* ret = PyList_New(result->num_selections);
    if (ret == NULL) {
        PyErr_Format(PyExc_MemoryError, "failed to allocate list in grind_selectors");
        return NULL;
    }

    for (unsigned int i = 0; i < result->num_selections; i++) {
        struct lsof_selection *sel = &result->selections[i];
        PyObject* sel_dict = build_selection(state, sel);

        if(sel_dict == NULL) {
            Py_CLEAR(ret);
            return NULL;
        }

        PyList_SetItem(ret, i, sel_dict);
    }

    return ret;
}

static PyObject* context_gather(ContextObject *self, PyObject *args) 
{
    assert(self->ctx);
    struct lsof_result *result = NULL;
    enum lsof_error err = lsof_gather(self->ctx, &result);

    PyObject* processes = NULL;
    PyObject* selections = NULL;

    struct ModuleState* state = get_lsof_state_from_self((PyObject*)self);
    //printf("grind_processes state %p\n", state);

    if (err != LSOF_SUCCESS) {
        PyErr_Format(PyExc_RuntimeError, "lsof_gather failed, err %d", err);
    } else {
        processes = grind_processes(state, result);
        selections = grind_selections(state, result);
    }

    // lsof_free_result doesn't like NULL
    if (result != NULL) {
        lsof_free_result(result);
    }
    
    if (processes == NULL || selections == NULL) {
        Py_XDECREF(processes);
        Py_XDECREF(selections);
        return NULL;
    }
    
    return PyTuple_Pack(2, processes, selections);
}

static PyObject* context_select(ContextObject *self, PyObject *args, PyObject *kw) 
{
    if (PyTuple_Size(args) > 0) {
        PyErr_Format(PyExc_ValueError, "select only takes keyword arguments");
        return NULL;
    }

    int kw_size = PyDict_Size(kw);
    if (kw_size < 0) {
        PyErr_Format(PyExc_ValueError, "at least one kw arg required");
        return NULL;
    }

    printf("select: got %d kwargs\n", kw_size);
    int required_params = 2;

    // did we get an exclude param?
    int exclude = 0;
    PyObject* v = PyDict_GetItemString(kw, "exclude");
    if (v != NULL) {
        exclude = PyLong_AsInt(v) != 0;
    } else {
        required_params--;
    }

    printf("exclude %d \n",exclude);

    if (kw_size != required_params) {
        PyErr_Format(PyExc_ValueError, "soz");
        return NULL;
    }

    PyObject* val = NULL;
    enum lsof_error err = LSOF_SUCCESS;

    if((val = PyDict_GetItemString(kw, "command"))) {
        char* cmd = NULL;
        //Py_BuildValue("s", &cmd);
    } else if ((val = PyDict_GetItemString(kw, "uid"))) {
        uint32_t uid = PyLong_AsUnsignedLong(val);
        if (PyErr_Occurred()) {
            return NULL;
        }

        printf("select_uid uid %u exclude %d\n", uid, exclude);

        err = lsof_select_uid(self->ctx, uid, exclude);

    } else if ((val = PyDict_GetItemString(kw, "pid"))) {
        pid_t pid = PyLong_AsPid(val);
        if (PyErr_Occurred()) {
            return NULL;
        }

        printf("select_pid pid %u exclude %d\n", pid, exclude);

        err = lsof_select_pid(self->ctx, pid, exclude);

    } else if ((val = PyDict_GetItemString(kw, "pgid"))) {
        pid_t pgid = PyLong_AsPid(val);
        if (PyErr_Occurred()) {
            return NULL;
        }

        printf("select_pgid pgid %u exclude %d\n", pgid, exclude);

        err = lsof_select_pgid(self->ctx, pgid, exclude);
    } else {
        // unknown param
        PyErr_Format(PyExc_ValueError, "soz2");
        return NULL;
    }

    if (err != LSOF_SUCCESS) {
        PyErr_Format(PyExc_RuntimeError, "lsof_select_uid failed, err %d", err);
        return NULL;
    }

    Py_RETURN_NONE;
}

static PyObject* context_select_process(ContextObject *self, PyObject *args, PyObject *kw) 
{
    assert(self->ctx);
    char* command = NULL;
    int exclude = 0;

    static char *kwlist[] = {"command", "exclude", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kw, "s|p", kwlist, &command, &exclude)) {
        return NULL;
    }

    enum lsof_error err = lsof_select_process(self->ctx, command, exclude);
    if (err != LSOF_SUCCESS) {
        PyErr_Format(PyExc_RuntimeError, "lsof_select_process failed, err %d", err);
    }

    Py_RETURN_NONE;
}

static PyObject* context_select_process_regex(ContextObject *self, PyObject *args, PyObject *kw) 
{
    assert(self->ctx);
    char* command_regex = NULL;

    static char *kwlist[] = {"regex", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kw, "s", kwlist, &command_regex)) {
        return NULL;
    }

    enum lsof_error err = lsof_select_process_regex(self->ctx, command_regex);
    if (err != LSOF_SUCCESS) {
        PyErr_Format(PyExc_RuntimeError, "lsof_select_process_regex failed, err %d", err);
    }

    Py_RETURN_NONE;
}

static PyObject* context_select_login(ContextObject *self, PyObject *args, PyObject *kw) 
{
    assert(self->ctx);
    char* login = NULL;
    int exclude = 0;

    static char *kwlist[] = {"login", "exclude", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kw, "s|p", kwlist, &login, &exclude)) {
        return NULL;
    }

    enum lsof_error err = lsof_select_login(self->ctx, login, exclude);
    if (err != LSOF_SUCCESS) {
        PyErr_Format(PyExc_RuntimeError, "lsof_select_login failed, err %d", err);
    }

    Py_RETURN_NONE;
}

static PyObject* context_select_pid(ContextObject *self, PyObject *args, PyObject *kw) 
{
    assert(self->ctx);
    pid_t pid;
    int exclude = 0;

    // FIXME: add exclude params
    static char *kwlist[] = {"pid", "exclude", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kw, _Py_PARSE_PID "|p", kwlist, &pid, &exclude)) {
        return NULL;
    }

    enum lsof_error err = lsof_select_pid(self->ctx, pid, exclude);
    if (err != LSOF_SUCCESS) {
        PyErr_Format(PyExc_RuntimeError, "lsof_select_pid failed, err %d", err);
    }

    Py_RETURN_NONE;
}

static PyObject* context_select_pgid(ContextObject *self, PyObject *args, PyObject *kw) 
{
    assert(self->ctx);
    pid_t pgid = 0;
    int exclude = 0;

    static char *kwlist[] = {"pgid", "exclude", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kw, _Py_PARSE_PID "|p", kwlist, &pgid, &exclude)) {
        return NULL;
    }

    printf("select_pgid pgid %u exclude %d\n", pgid, exclude);

    enum lsof_error err = lsof_select_pid(self->ctx, pgid, 0);
    if (err != LSOF_SUCCESS) {
        PyErr_Format(PyExc_RuntimeError, "lsof_select_pgid failed, err %d", err);
    }

    Py_RETURN_NONE;
}

static PyObject* context_select_uid(ContextObject *self, PyObject *args, PyObject *kw) 
{
    assert(self->ctx);
    uid_t uid = 0;
    int exclude = 0;

    static char *kwlist[] = {"uid", "exclude", NULL};

    if(!PyArg_ParseTupleAndKeywords(args, kw, "i|p", kwlist, &uid, &exclude)) {
        return NULL;
    }

    printf("select_uid uid %u exclude %d\n", uid, exclude);

    enum lsof_error err = lsof_select_uid(self->ctx, uid, 0);
    if (err != LSOF_SUCCESS) {
        PyErr_Format(PyExc_RuntimeError, "lsof_select_uid failed, err %d", err);
    }

    Py_RETURN_NONE;
}

static PyObject* context_logic_and(ContextObject *self, PyObject *args) 
{
    assert(self->ctx);
    enum lsof_error err = lsof_logic_and(self->ctx);

    if (err != LSOF_SUCCESS) {
        PyErr_Format(PyExc_RuntimeError, "lsof_logic_and failed, err %d", err);
    }

    Py_RETURN_NONE;
}

static int context_init(ContextObject *self, PyObject *args, PyObject *kwds)
{
    // FIXME: reject all args
    //
    struct lsof_context* ctx = lsof_new();
    if (ctx == NULL) {
        PyErr_Format(PyExc_MemoryError, "failed to allocate a context");
        return -1;
    }
    self->ctx = ctx;
    printf("context init self %p ctx %p refcnt %ld\n", self, self->ctx, 
            Py_REFCNT((PyObject*)self));

    return 0;
}

static void context_finalize(ContextObject *self) 
{
    printf("context finalize self %p ctx %p\n", self, self->ctx);

    // lsof_destroy() handles NULL ptr 
    lsof_destroy(self->ctx);
    self->ctx = NULL;
}

static int context_traverse(ContextObject *self, visitproc visit, void *arg)
{
    // printf("context traverse %p ctx %p\n", self, self->ctx);
    Py_VISIT(Py_TYPE(self));
    return 0;
}

static void context_dealloc(ContextObject *self)
{ 
    printf("context dealloc self %p ctx %p\n", self, self->ctx);

    PyObject* s = (PyObject*)self;
    if (PyObject_CallFinalizerFromDealloc(s) < 0) {
        return;
    }

    assert(self->ctx == NULL);

    PyTypeObject *tp = Py_TYPE(self);
    PyObject_GC_UnTrack(s);
    tp->tp_free(s);
    Py_DECREF(tp);
}

static PyMethodDef context_methods[] = {
    {"select", (PyCFunction) context_select, METH_VARARGS | METH_KEYWORDS, 
        "select_pid desc"},
    {"select_pid", (PyCFunction) context_select_pid, METH_VARARGS | METH_KEYWORDS, 
        "select_pid desc"},
    {"select_pgid", (PyCFunction) context_select_pgid, METH_VARARGS | METH_KEYWORDS, 
        "select_pgid desc"},
    {"select_uid", (PyCFunction) context_select_uid, METH_VARARGS | METH_KEYWORDS, 
        "select_uid desc"},
    {"select_process", (PyCFunction) context_select_process, METH_VARARGS | METH_KEYWORDS, 
        "select_process desc"},
    {"select_process_regex", (PyCFunction) context_select_process_regex, METH_VARARGS | METH_KEYWORDS, 
        "select_process_regex desc"},
    {"select_login", (PyCFunction) context_select_login, METH_VARARGS | METH_KEYWORDS,
        "select_login desc"},
    {"logic_and", (PyCFunction) context_logic_and, METH_NOARGS, "logic_and desc"},
    {"gather", (PyCFunction) context_gather , METH_NOARGS, "gather desc"},
    {NULL, NULL, 0, NULL} 
};

static PyType_Slot context_type_slots[] = {
    //{Py_tp_doc, (char*)Writer_Type_doc},
    {Py_tp_init, context_init},
    {Py_tp_finalize, context_finalize},
    {Py_tp_traverse, context_traverse},
    {Py_tp_dealloc, context_dealloc},
    {Py_tp_methods, context_methods},
    {0, NULL}
};

PyType_Spec context_type_spec = {
    .name = "lsof.context",
    .basicsize = sizeof(ContextObject),
    .flags = Py_TPFLAGS_DEFAULT | Py_TPFLAGS_IMMUTABLETYPE | 
        Py_TPFLAGS_HEAPTYPE | Py_TPFLAGS_HAVE_GC,
    .slots = context_type_slots,
};

static int lsof_exec(PyObject *module) {
    printf("lsof_exec mod=%p\n", module);

    if(!build_enums(module)) {
        return -1;
    }

    PyObject* context_type = PyType_FromModuleAndSpec(module, &context_type_spec, NULL);
    if(context_type == NULL) {
        return -1;
    }

    if(PyType_Ready((PyTypeObject*)context_type) < 0) {
        return -1;
    }

    printf("lsof_exec: type is %p\n", context_type);

    printf("context refcnt %ld\n", Py_REFCNT(context_type));

    if(PyModule_AddObject(module, "context", context_type) < 0) {
        return -1;
    }

    printf("context refcnt %ld\n", Py_REFCNT(context_type));
    printf("lsof_exec done \n\n");

    return 0;
}

static int lsof_traverse(PyObject *module, visitproc visit, void *arg) {
    struct ModuleState* state = get_lsof_state(module);
    printf("lsof_traverse module %p state %p\n", module, state);

    // not certain if this is strictly nescessary as these guys only
    // hold refs to enum values
    Py_VISIT(state->lsof_file_access_mode_enums);
    Py_VISIT(state->lsof_lock_mode_enums);
    Py_VISIT(state->lsof_file_type_enums);
    Py_VISIT(state->lsof_fd_type_enums);
    Py_VISIT(state->lsof_selection_type_enums);
    return 0;
}

static int lsof_clear(PyObject *module) {
    struct ModuleState* state = get_lsof_state(module);
    printf("lsof_clear module %p state %p\n", module, state);

    Py_XDECREF(state->lsof_file_access_mode_enums);
    Py_XDECREF(state->lsof_lock_mode_enums);
    Py_XDECREF(state->lsof_file_type_enums);
    Py_XDECREF(state->lsof_fd_type_enums);
    Py_XDECREF(state->lsof_selection_type_enums);
    return 0;
}

static PyModuleDef_Slot lsof_slots[] = {
    {Py_mod_exec, lsof_exec},
    {Py_mod_multiple_interpreters, Py_MOD_PER_INTERPRETER_GIL_SUPPORTED},
    {Py_mod_gil, Py_MOD_GIL_NOT_USED},
    {0, NULL}
};

    //.flags = Py_TPFLAGS_DEFAULT | Py_TPFLAGS_BASETYPE | Py_TPFLAGS_IMMUTABLETYPE, 
static struct PyModuleDef lsof_module = {
    .m_base = PyModuleDef_HEAD_INIT,
    .m_name = "lsof",
    .m_doc  = "docstring FIXME",
    .m_size = sizeof(struct ModuleState),
    .m_slots = lsof_slots,
    .m_clear = lsof_clear,
    .m_traverse = lsof_traverse,
};

PyMODINIT_FUNC PyInit_lsof() {
    return PyModuleDef_Init(&lsof_module);
}

