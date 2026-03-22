#!zsh
set -e

PYTHON_DIR=$HOME/inst/python.debug/bin/
PYTHON_BIN=$PYTHON_DIR/python3
PIP_BIN=$PYTHON_DIR/pip3


#PYTHONPATH=build/lib.macosx-26.3-arm64-cpython-315-pydebug

(cd ..; make DEBUG="-g -Wno-nullability-completeness") 

#rm -f build/lib.macosx-26.0-arm64-cpython-314/lsof.cpython-314-darwin.so
#rm -f ./build/temp.macosx-26.0-arm64-cpython-314/py_lsof.o 

$PIP_BIN install -e .
$PYTHON_BIN tester.py
