from distutils.core import setup, Extension

pylsof = Extension(
    "pylsof",
    sources=["pylsof.c"],
    library_dirs=['../lib'],
    libraries=["lsof"],
    extra_objects=[
        '../ddev.o','../dfile.o','../dmnt.o', '../dprint.o', '../dproc.o', 
        '../dsock.o', '../dstore.o', '../arg.o', '../print.o', '../ptti.o', 
        '../store.o', '../usage.o', '../util.o'
        ]
)

description = "python bindings for lsof - LiSt Open Files."
setup(
        name="pylsof", version="1.0", description=description,
        ext_modules=[pylsof],
)

