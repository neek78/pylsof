#!/usr/bin/env python3

# based on psutil's setup.py

"""Python bindings for lsof.

"""
import os
import sys
import sysconfig
import warnings

WINDOWS = os.name == "nt"
LINUX = sys.platform.startswith("linux")
MACOS = sys.platform.startswith("darwin")

PYPY = '__pypy__' in sys.builtin_module_names
PY36_PLUS = sys.version_info[:2] >= (3, 6)
PY37_PLUS = sys.version_info[:2] >= (3, 7)
CP36_PLUS = PY36_PLUS and sys.implementation.name == "cpython"
CP37_PLUS = PY37_PLUS and sys.implementation.name == "cpython"
Py_GIL_DISABLED = sysconfig.get_config_var("Py_GIL_DISABLED")

if sys.version_info[0] == 2:
    sys.exit("""lsof's python bindings require Python3""")

if WINDOWS:
    sys.exit("""lsof isn't supported on Windows""")

with warnings.catch_warnings():
    warnings.simplefilter("ignore")
    try:
        import setuptools
        from setuptools import Extension
        from setuptools import setup
    except ImportError:
        setuptools = None
        from distutils.core import Extension
        from distutils.core import setup

HERE = os.path.abspath(os.path.dirname(__file__))

TEST_DEPS = [
    "pytest",
    "pytest-instafail",
    "pytest-xdist",
    "setuptools",
]

# Development deps, installable via `pip install .[dev]` or
# `make install-pydeps-dev`.
DEV_DEPS = TEST_DEPS + [
    "packaging",
    "pylint",
    "pyperf",
    "pypinfo",
    "toml-sort",
    "wheel",
]

# The pre-processor macros that are passed to the C compiler when
# building the extension.
macros = []

# Py_LIMITED_API lets us create a single wheel which works with multiple
# python versions, including unreleased ones.
if setuptools and CP36_PLUS and (MACOS or LINUX) and not Py_GIL_DISABLED:
    py_limited_api = {"py_limited_api": True}
    options = {"bdist_wheel": {"py_limited_api": "cp36"}}
    macros.append(('Py_LIMITED_API', '0x03060000'))
else:
    py_limited_api = {}
    options = {}

def has_python_h():
    include_dir = sysconfig.get_path("include")
    return os.path.exists(os.path.join(include_dir, "Python.h"))

if MACOS:
    objects=[
        '../ddev.o','../dfile.o','../dmnt.o', '../dprint.o', '../dproc.o', 
        '../dsock.o', '../dstore.o', 
        '../arg.o', '../print.o', '../ptti.o', 
        '../store.o', '../usage.o', '../util.o'
        ]
elif LINUX:
    objects=[
        '../dfile.o','../dmnt.o', '../dprint.o', '../dproc.o', 
        '../dsock.o', '../dstore.o', '../main.o', '../dnode.o',
        '../arg.o', '../print.o',
        '../store.o', '../usage.o', '../util.o'
        ]
else:
    sys.exit("""not setup for building on this platform yet""")


lsof = Extension(
    "lsof",
    sources=["lsof.c"],
    library_dirs=['../lib'],
    libraries=["lsof"],
    extra_compile_args=['-g','-O0'],
    extra_objects=objects
)

def main():
    kwargs = dict(
        name='lsof',
        version="4.99.5", #FIXME
        description="Cross-platform lib for process and system monitoring.",
        #long_description=get_long_description(),
        #long_description_content_type='text/x-rst',
        keywords=[
            'ps', 'kill', 'free', 'lsof', 'netstat', 
        ],
        # fmt: on
        #author='Giampaolo Rodola',
        #author_email='g.rodola@gmail.com',
        #url='https://github.com/giampaolo/psutil',
        platforms='Platform Independent',
        #license='BSD-3-Clause',
        packages=['lsof'],
        ext_modules=[lsof],
        options=options,
        classifiers=[
            "Development Status :: 3 - Alpha",
            'Environment :: Console',
            'Intended Audience :: Developers',
            'Intended Audience :: Information Technology',
            'Intended Audience :: System Administrators',
            'Operating System :: MacOS :: MacOS X',
            'Operating System :: OS Independent',
            'Operating System :: POSIX :: AIX',
            'Operating System :: POSIX :: BSD :: FreeBSD',
            'Operating System :: POSIX :: BSD :: NetBSD',
            'Operating System :: POSIX :: BSD :: OpenBSD',
            'Operating System :: POSIX :: BSD',
            'Operating System :: POSIX :: Linux',
            'Operating System :: POSIX :: SunOS/Solaris',
            'Operating System :: POSIX',
            'Programming Language :: C',
            'Programming Language :: Python :: 3',
            'Programming Language :: Python :: Implementation :: CPython',
            # 'Programming Language :: Python :: Implementation :: PyPy',
            'Programming Language :: Python',
            'Topic :: Software Development :: Libraries :: Python Modules',
            'Topic :: Software Development :: Libraries',
            'Topic :: System :: Monitoring',
            'Topic :: System :: Networking :: Monitoring',
            'Topic :: System :: Networking',
            'Topic :: System :: Operating System',
            'Topic :: System :: Systems Administration',
            'Topic :: Utilities',
        ],
    )
    if setuptools is not None:
        extras_require = {
            "dev": DEV_DEPS,
            "test": TEST_DEPS,
        }
        kwargs.update(
            python_requires=">=3.6",
            extras_require=extras_require,
            zip_safe=False,
        )
    success = False
    setup(**kwargs)
    success = True

if __name__ == '__main__':
    main()
