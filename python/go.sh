#!zsh
set -e

PYTHON_BIN=$HOME/inst/python.debug/bin/python3
#PYTHONPATH=build/lib.macosx-26.3-arm64-cpython-315-pydebug

(cd ..; make DEBUG="-g -Wno-nullability-completeness") 

#rm -f build/lib.macosx-26.0-arm64-cpython-314/lsof.cpython-314-darwin.so
#rm -f ./build/temp.macosx-26.0-arm64-cpython-314/py_lsof.o 

$PYTHON_BIN setup.py install
$PYTHON_BIN tester.py
