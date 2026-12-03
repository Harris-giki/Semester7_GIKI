"""
ASSEMBLER + NovaVM (the target machine)

1. assemble(asm_text)
      Reads the assembly produced by codegen.py, finds the address of every
      label, and turns each line into an Instruction object.

2. machine_code_listing(program)
      Encodes every instruction as BYTES (opcode + operands), i.e. the real
      "machine code" of the NovaVM, and prints it as a hex dump.

3. NovaVM(program).run()
      A simulator of the machine: registers, memory, stack and a
      fetch-decode-execute loop. It runs the machine code and returns the
      program's output.
"""

import json
import struct
from .errors import CompileError
from .operations import binary_op, unary_op

REGISTERS = ['R0', 'R1', 'R2', 'R3', 'R4', 'R5', 'R6', 'R7', 'SP', 'FP']

# Every instruction has a numeric OPCODE (this is what the hardware would see)
OPCODES = {
    'HALT': 0x00, 'LI': 0x01, 'LOAD': 0x02, 'STORE': 0x03, 'LEA': 0x04, 'MOV': 0x05,
    'ADD': 0x10, 'SUB': 0x11, 'MUL': 0x12, 'DIV': 0x13, 'MOD': 0x14, 'ADDI': 0x15,
    'NEG': 0x16, 'NOT': 0x17, 'ITOF': 0x18,
    'SLT': 0x20, 'SLE': 0x21, 'SGT': 0x22, 'SGE': 0x23, 'SEQ': 0x24, 'SNE': 0x25,
    'JMP': 0x30, 'JZ': 0x31, 'JNZ': 0x32, 'CALL': 0x33, 'RET': 0x34,
    'PUSH': 0x40, 'POP': 0x41,
    'PRINT': 0x50, 'PRINTS': 0x51, 'PRINTLN': 0x52,
}

# instruction -> operator used to compute it
ALU = {
    'ADD': '+', 'SUB': '-', 'MUL': '*', 'DIV': '/', 'MOD': '%',
    'SLT': '<', 'SLE': '<=', 'SGT': '>', 'SGE': '>=', 'SEQ': '==', 'SNE': '!=',
}
UNARY = {'NEG': 'neg', 'NOT': 'not', 'ITOF': 'itof'}


class Instruction:
    def __init__(self, op, args, text):
        self.op = op
        self.args = args        # decoded operands, e.g. ('reg','R1'), ('imm',5), ('fp',-3)
        self.text = text        # original assembly text (for listings)


# ============================== assembler =================================
def strip_comment(line):
    """Remove '; comment' but not a ';' that is inside a "string"."""
    in_string = False
    escaped = False
    for i, ch in enumerate(line):
        if escaped:
            escaped = False
        elif ch == '\\':
            escaped = True
        elif ch == '"':
            in_string = not in_string
        elif ch == ';' and not in_string:
            return line[:i]
    return line


def decode_operand(text):
    text = text.strip()
    if text in REGISTERS:
        return ('reg', text)
    if text.startswith('[') and text.endswith(']'):
        inner = text[1:-1]
        if inner in REGISTERS:
            return ('ind', inner)                      # [R1]   register indirect
        if inner.startswith('FP'):
            return ('fp', int(inner[2:]))              # [FP+2] base + offset
        return ('abs', int(inner))                     # [100]  direct address
    if text == 'true':
        return ('imm', True)
    if text == 'false':
        return ('imm', False)
    try:
        return ('imm', int(text))
    except ValueError:
        pass
    try:
        return ('imm', float(text))
    except ValueError:
        pass
    return ('label', text)


def assemble(asm_text):
    """Two passes: (1) find label addresses, (2) decode instructions."""
    program = []
    labels = {}
    globals_size = 0
    for raw in asm_text.split('\n'):
        line = strip_comment(raw).strip()
        if not line:
            continue
        if line.startswith('.globals'):
            globals_size = int(line.split()[1])
            continue
        if line.endswith(':'):
            labels[line[:-1]] = len(program)          # label = address of next instruction
            continue
        parts = line.split(None, 1)
        op = parts[0]
        rest = parts[1] if len(parts) > 1 else ''
        if op == 'PRINTS':
            args = [('str', json.loads(rest))]
        else:
            args = [decode_operand(a) for a in rest.split(',')] if rest else []
        program.append(Instruction(op, args, line))

    # resolve labels to addresses
    for ins in program:
        for i, (kind, value) in enumerate(ins.args):
            if kind == 'label':
                if value not in labels:
                    raise CompileError('Assembler', 'unknown label ' + value)
                ins.args[i] = ('addr', labels[value])
    return program, labels, globals_size


# =========================== machine code bytes ===========================
def encode(ins):
    """Encode one instruction as bytes: [opcode] [operand] [operand] ..."""
    data = bytes([OPCODES[ins.op]])
    for kind, value in ins.args:
        if kind == 'reg':
            data += bytes([REGISTERS.index(value)])
        elif kind == 'ind':
            data += bytes([0xA0, REGISTERS.index(value)])
        elif kind == 'fp':
            data += bytes([0xB0]) + struct.pack('>h', value)
        elif kind == 'abs':
            data += bytes([0xC0]) + struct.pack('>H', value)
        elif kind == 'addr':
            data += struct.pack('>H', value)
        elif kind == 'imm':
            if isinstance(value, bool):
                data += bytes([1 if value else 0])
            elif isinstance(value, int):
                data += struct.pack('>i', value)
            else:
                data += struct.pack('>d', value)
        elif kind == 'str':
            raw = value.encode('utf-8')
            data += bytes([len(raw)]) + raw
    return data


def machine_code_listing(program, labels):
    addr_to_label = {}
    for name, addr in labels.items():
        addr_to_label.setdefault(addr, []).append(name)
    lines = ['ADDR  MACHINE CODE (hex)                 ASSEMBLY',
             '-' * 78]
    total = 0
    for addr, ins in enumerate(program):
        for name in addr_to_label.get(addr, []):
            lines.append('      <%s>' % name)
        code = encode(ins)
        total += len(code)
        hexs = ' '.join('%02X' % b for b in code)
        if len(hexs) > 36:
            hexs = hexs[:33] + '...'
        lines.append('%04d  %-36s %s' % (addr, hexs, ins.text))
    lines.append('-' * 78)
    lines.append('%d instructions, %d bytes of machine code' % (len(program), total))
    return '\n'.join(lines)


# ================================ the VM ==================================
def show(v):
    if isinstance(v, bool):
        return 'true' if v else 'false'
    return str(v)


class NovaVM:
    def __init__(self, program, labels, globals_size, memory_size=65536, max_steps=20000000):
        self.program = program
        self.labels = labels
        self.memory = [0] * memory_size
        self.reg = dict((r, 0) for r in REGISTERS)
        self.reg['SP'] = globals_size            # stack starts after the globals
        self.reg['FP'] = globals_size
        self.max_steps = max_steps
        self.steps = 0
        self.output = []                         # finished output lines
        self.current_line = ''

    def error(self, msg):
        raise CompileError('Runtime', msg)

    def value(self, arg):
        kind, v = arg
        if kind == 'imm':
            return v
        return self.reg[v]

    def address(self, arg):
        kind, v = arg
        if kind == 'abs':
            a = v
        elif kind == 'fp':
            a = self.reg['FP'] + v
        else:                                    # 'ind'
            a = self.reg[v]
        if not isinstance(a, int) or a < 0 or a >= len(self.memory):
            self.error('invalid memory address %s (array index out of range?)' % a)
        return a

    def push(self, value):
        if self.reg['SP'] >= len(self.memory):
            self.error('stack overflow (recursion too deep?)')
        self.memory[self.reg['SP']] = value
        self.reg['SP'] += 1

    def pop(self):
        self.reg['SP'] -= 1
        return self.memory[self.reg['SP']]

    def run(self):
        pc = self.labels['_start']
        R = self.reg
        while True:
            self.steps += 1
            if self.steps > self.max_steps:
                self.error('program ran too long (infinite loop?)')
            ins = self.program[pc]           # FETCH
            pc += 1
            op, a = ins.op, ins.args         # DECODE
            # EXECUTE
            if op == 'LI':
                R[a[0][1]] = a[1][1]
            elif op == 'LOAD':
                R[a[0][1]] = self.memory[self.address(a[1])]
            elif op == 'STORE':
                self.memory[self.address(a[1])] = R[a[0][1]]
            elif op == 'LEA':
                R[a[0][1]] = self.address(a[1])
            elif op == 'MOV':
                R[a[0][1]] = R[a[1][1]]
            elif op == 'ADDI':
                R[a[0][1]] = R[a[1][1]] + a[2][1]
                if R['SP'] >= len(self.memory):
                    self.error('stack overflow (recursion too deep?)')
            elif op in ALU:
                try:
                    R[a[0][1]] = binary_op(ALU[op], R[a[1][1]], R[a[2][1]])
                except ZeroDivisionError:
                    self.error('division by zero')
            elif op in UNARY:
                R[a[0][1]] = unary_op(UNARY[op], R[a[1][1]])
            elif op == 'JMP':
                pc = a[0][1]
            elif op == 'JZ':
                if not R[a[0][1]]:
                    pc = a[1][1]
            elif op == 'JNZ':
                if R[a[0][1]]:
                    pc = a[1][1]
            elif op == 'PUSH':
                self.push(R[a[0][1]])
            elif op == 'POP':
                R[a[0][1]] = self.pop()
            elif op == 'CALL':
                self.push(pc)                # save the return address
                pc = a[0][1]
            elif op == 'RET':
                pc = self.pop()
            elif op == 'PRINT':
                self.current_line += show(R[a[0][1]])
            elif op == 'PRINTS':
                self.current_line += a[0][1]
            elif op == 'PRINTLN':
                self.output.append(self.current_line)
                self.current_line = ''
            elif op == 'HALT':
                break
            else:
                self.error('unknown instruction ' + op)
        if self.current_line:
            self.output.append(self.current_line)
        return '\n'.join(self.output)
