"""Render report/report.md to report/report.pdf.

Usage: uv run --no-project --with markdown python bench/make_pdf.py
Needs Google Chrome (used headless to print the HTML to PDF).
"""
import os
import subprocess
import sys

import markdown

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
SRC = os.path.join(ROOT, "report", "report.md")
HTML = os.path.join(ROOT, "report", "report.html")
PDF = os.path.join(ROOT, "report", "report.pdf")
CHROME = "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome"

CSS = """
@page { size: A4; margin: 16mm 14mm; }
body { font-family: -apple-system, Helvetica, Arial, sans-serif; font-size: 10.5pt;
       line-height: 1.45; color: #111; }
h1 { font-size: 20pt; margin: 0 0 4pt; }
h2 { font-size: 14pt; border-bottom: 1px solid #ccc; padding-bottom: 2pt; margin-top: 18pt; }
h3 { font-size: 11.5pt; margin-top: 12pt; page-break-after: avoid; }
table { border-collapse: collapse; margin: 6pt 0 10pt; font-size: 8.5pt; page-break-inside: auto; }
tr { page-break-inside: avoid; }
th, td { border: 1px solid #bbb; padding: 2pt 5pt; text-align: left; }
th { background: #f0f0f0; }
code { font-family: Menlo, monospace; font-size: 9pt; background: #f4f4f4; padding: 0 2px; }
pre { background: #f4f4f4; padding: 6pt; font-size: 8.5pt; overflow-x: auto; }
pre code { background: none; }
img { max-width: 82%; max-height: 92mm; display: block; margin: 8pt auto 2pt; page-break-inside: avoid; }
p.caption { text-align: center; font-size: 9pt; color: #444; margin: 0 0 10pt; }
"""

with open(SRC, encoding="utf-8") as f:
    body = markdown.markdown(f.read(), extensions=["tables", "fenced_code"])
with open(HTML, "w", encoding="utf-8") as f:
    f.write(f"<!DOCTYPE html><html><head><meta charset='utf-8'><title>CS417 Report</title>"
            f"<style>{CSS}</style></head><body>{body}</body></html>")

if not os.path.exists(CHROME):
    sys.exit("Chrome not found; open report/report.html in a browser and print to PDF")
subprocess.run([CHROME, "--headless", "--disable-gpu", "--no-pdf-header-footer",
                f"--print-to-pdf={PDF}", "file://" + os.path.abspath(HTML)],
               check=True, capture_output=True)
os.remove(HTML)
print("wrote", os.path.relpath(PDF, ROOT))
