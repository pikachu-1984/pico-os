set pagination off
set architecture riscv:rv32
target extended-remote localhost:3333
monitor reset halt
break main
continue
