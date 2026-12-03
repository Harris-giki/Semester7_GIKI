"""
gui.py - Graphical interface of the NovaC compiler (Tkinter).

    python gui.py

Left side : a code editor (type a program or open an example).
Right side: one tab for every phase of the compiler.
Press "Compile & Run" (or F5) to run all the phases.
"""

import os
import tkinter as tk
from tkinter import ttk, filedialog, messagebox
from tkinter.scrolledtext import ScrolledText

from compiler.driver import compile_source

HERE = os.path.dirname(os.path.abspath(__file__))
EXAMPLES_DIR = os.path.join(HERE, 'examples')
MONO = ('Courier', 13)

TABS = [
    ('1. Tokens', 'tokens'),
    ('2. Parse Tree', 'ast'),
    ('3. Semantic', 'symbols'),
    ('4. TAC', 'ir'),
    ('5. Optimized', 'optimized'),
    ('6. Assembly', 'asm'),
    ('Machine Code', 'machine'),
    ('Output', 'output'),
]


class CompilerGUI:
    def __init__(self, root):
        self.root = root
        self.current_file = None
        root.title('NovaC Compiler')
        root.geometry('1300x780')

        # ---------------- toolbar ----------------
        bar = tk.Frame(root, pady=4)
        bar.pack(side=tk.TOP, fill=tk.X)
        tk.Button(bar, text='Open...', command=self.open_file).pack(side=tk.LEFT, padx=3)
        tk.Button(bar, text='Save', command=self.save_file).pack(side=tk.LEFT, padx=3)
        tk.Button(bar, text='Compile & Run  (F5)', command=self.compile).pack(side=tk.LEFT, padx=10)
        self.optimize = tk.BooleanVar(value=True)
        tk.Checkbutton(bar, text='Optimize', variable=self.optimize).pack(side=tk.LEFT)

        tk.Label(bar, text='   Examples:').pack(side=tk.LEFT)
        self.example_var = tk.StringVar()
        examples = sorted(f for f in os.listdir(EXAMPLES_DIR) if f.endswith('.nc'))
        box = ttk.Combobox(bar, textvariable=self.example_var, values=examples, width=28, state='readonly')
        box.pack(side=tk.LEFT, padx=3)
        box.bind('<<ComboboxSelected>>', self.load_example)

        # ---------------- main area ----------------
        panes = tk.PanedWindow(root, orient=tk.HORIZONTAL, sashwidth=6)
        panes.pack(fill=tk.BOTH, expand=True)

        left = tk.Frame(panes)
        tk.Label(left, text='Source code (.nc)', anchor='w').pack(fill=tk.X)
        self.editor = ScrolledText(left, font=MONO, undo=True, wrap=tk.NONE)
        self.editor.pack(fill=tk.BOTH, expand=True)
        panes.add(left, width=520)

        self.notebook = ttk.Notebook(panes)
        self.views = {}
        for title, key in TABS:
            text = ScrolledText(self.notebook, font=MONO, wrap=tk.NONE)
            self.notebook.add(text, text=title)
            self.views[key] = text
        panes.add(self.notebook)

        # ---------------- status bar ----------------
        self.status = tk.Label(root, text='Ready', anchor='w', relief=tk.SUNKEN, padx=6)
        self.status.pack(side=tk.BOTTOM, fill=tk.X)

        root.bind('<F5>', lambda e: self.compile())

        if examples:
            self.example_var.set(examples[0])
            self.load_example()

    # ------------------------------------------------------------ actions --
    def load_example(self, event=None):
        path = os.path.join(EXAMPLES_DIR, self.example_var.get())
        self.load_path(path)

    def load_path(self, path):
        with open(path) as f:
            source = f.read()
        self.editor.delete('1.0', tk.END)
        self.editor.insert('1.0', source)
        self.current_file = path
        self.root.title('NovaC Compiler - ' + os.path.basename(path))

    def open_file(self):
        path = filedialog.askopenfilename(initialdir=EXAMPLES_DIR,
                                          filetypes=[('NovaC files', '*.nc'), ('All files', '*.*')])
        if path:
            self.load_path(path)

    def save_file(self):
        path = self.current_file
        if path is None:
            path = filedialog.asksaveasfilename(defaultextension='.nc', initialdir=EXAMPLES_DIR)
            if not path:
                return
        with open(path, 'w') as f:
            f.write(self.editor.get('1.0', 'end-1c'))
        self.current_file = path
        self.status.config(text='Saved ' + path)

    def show(self, key, text):
        view = self.views[key]
        view.delete('1.0', tk.END)
        view.insert('1.0', text)

    def compile(self):
        source = self.editor.get('1.0', 'end-1c')
        result = compile_source(source, optimize=self.optimize.get())

        for _, key in TABS:
            self.show(key, result[key])
        if result['opt_report']:
            self.show('optimized', result['optimized'] + '\n\n' + result['opt_report'])

        if result['error']:
            self.status.config(text=result['error'], fg='red')
            out = result['output']
            self.show('output', (out + '\n\n' if out else '') + '*** ' + result['error'] + ' ***')
            self.notebook.select(len(TABS) - 1)
            self.highlight_error_line(result['error'])
        else:
            self.status.config(text='Compiled successfully. %d machine instructions executed, main returned %s.'
                               % (result['steps'], result['exit_code']), fg='dark green')
            self.notebook.select(len(TABS) - 1)
            self.editor.tag_remove('error', '1.0', tk.END)

    def highlight_error_line(self, message):
        self.editor.tag_remove('error', '1.0', tk.END)
        if '(line ' in message:
            line = message.split('(line ')[1].split(')')[0]
            self.editor.tag_add('error', '%s.0' % line, '%s.end' % line)
            self.editor.tag_config('error', background='#ffcccc')
            self.editor.see('%s.0' % line)


def main():
    root = tk.Tk()
    CompilerGUI(root)
    root.mainloop()


if __name__ == '__main__':
    try:
        main()
    except tk.TclError as e:
        messagebox.showerror('NovaC', str(e))
