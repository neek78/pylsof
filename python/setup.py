from distutils.core import setup, Extension

lsof = Extension(
    "lsof",
    sources=["py_lsof.c"],
    library_dirs=['../lib'],
    libraries=["lsof"],
    extra_compile_args=['-g','-O0'],
    extra_objects=[
        '../ddev.o','../dfile.o','../dmnt.o', '../dprint.o', '../dproc.o', 
        '../dsock.o', '../dstore.o', '../arg.o', '../print.o', '../ptti.o', 
        '../store.o', '../usage.o', '../util.o'
        ]
)

description = "python bindings for lsof - LiSt Open Files."
setup(
        name="lsof", version="1.0", description=description,
        ext_modules=[lsof],
)

