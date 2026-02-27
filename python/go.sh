#!zsh
set -e

(cd ..; make DEBUG="-g -Wno-nullability-completeness") 

rm -f build/lib.macosx-26.0-arm64-cpython-314/lsof.cpython-314-darwin.so
rm -f ./build/temp.macosx-26.0-arm64-cpython-314/py_lsof.o 
export PYTHONPATH=build/lib.macosx-26.0-arm64-cpython-314/
python3 setup.py build 
./tester.py
