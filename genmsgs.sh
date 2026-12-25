#!/bin/sh
script_dir=$(dirname "$0")
out_dir="$script_dir/include/vsm"
flatc --cpp --gen-mutable --gen-object-api --scoped-enums --gen-name-strings -o "$out_dir" "$script_dir/msg_types.fbs"
