#!zsh

(cd ..; make DEBUG="-g -Wno-nullability-completeness") && rm -f ./build/temp.macosx-26.0-arm64-cpython-314/py_lsof.o && python3 setup.py build && ./tester.py
