"""
errors.py - One error class used by every phase of the compiler.

Every phase (Lexical, Syntax, Semantic, Runtime) raises a CompileError
with the name of the phase, a message and (if known) the line number.
"""


class CompileError(Exception):
    def __init__(self, phase, message, line=None):
        super().__init__(message)
        self.phase = phase          # e.g. "Lexical", "Syntax", "Semantic", "Runtime"
        self.message = message
        self.line = line

    def __str__(self):
        if self.line is not None:
            return "%s Error (line %d): %s" % (self.phase, self.line, self.message)
        return "%s Error: %s" % (self.phase, self.message)
