#!/usr/bin/env python3
"""TASARIM_PLANI.md -> tasarim-plani.html (bağımsız, çevrimdışı açılır).
SVG şemalar HTML'e gömülür; dış kaynak yoktur. Kullanım: python3 tools/make_html.py
"""
import re, os
import markdown

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MD = os.path.join(ROOT, "docs", "TASARIM_PLANI.md")
OUT = os.path.join(ROOT, "docs", "tasarim-plani.html")

CSS = """
:root{--ink:#0F172A;--mut:#64748B;--acc:#F59E0B;--acc2:#00A94F;--bg:#F1F5F9;--card:#FFFFFF;--line:#E2E8F0;--code:#0D1319}
*{box-sizing:border-box}html{scroll-behavior:smooth}
body{margin:0;font-family:'Segoe UI',system-ui,-apple-system,Arial,sans-serif;background:var(--bg);color:var(--ink);line-height:1.65}
.hero{background:linear-gradient(135deg,#0F172A 0%,#1E293B 60%,#134E4A 100%);color:#F8FAFC;padding:44px 32px 36px}
.hero-in{max-width:1240px;margin:0 auto}
.hero h1{margin:0;font-size:34px;letter-spacing:.3px}
.hero h1 span{color:var(--acc)}
.hero p.sub{margin:8px 0 18px;color:#CBD5E1;font-size:15.5px}
.badges{display:flex;flex-wrap:wrap;gap:8px;margin-bottom:18px}
.badge{background:rgba(255,255,255,.08);border:1px solid rgba(255,255,255,.18);border-radius:999px;padding:4px 14px;font-size:12.5px;color:#E2E8F0}
.badge.hot{background:var(--acc);color:#111827;border-color:var(--acc);font-weight:700}
.stats{display:flex;flex-wrap:wrap;gap:26px}
.stat b{display:block;font-size:22px;color:var(--acc)}
.stat i{font-style:normal;font-size:11.5px;color:#94A3B8;text-transform:uppercase;letter-spacing:.6px}
.wrap{max-width:1240px;margin:26px auto 60px;padding:0 24px;display:grid;grid-template-columns:262px minmax(0,1fr);gap:26px;align-items:start}
nav.toc{position:sticky;top:18px;background:var(--card);border:1px solid var(--line);border-radius:14px;padding:16px 10px 16px 16px;max-height:calc(100vh - 36px);overflow:auto;font-size:12.8px}
nav.toc .toc-title{font-weight:800;font-size:11px;letter-spacing:1.2px;color:var(--mut);margin:0 0 8px}
nav.toc ul{list-style:none;margin:0;padding-left:0}
nav.toc ul ul{padding-left:12px;border-left:1px solid var(--line);margin-left:4px}
nav.toc li{margin:2px 0}
nav.toc a{color:#334155;text-decoration:none;display:block;padding:3px 8px;border-radius:7px}
nav.toc a:hover{background:#FEF3C7;color:#92400E}
main{background:var(--card);border:1px solid var(--line);border-radius:16px;padding:34px 42px 46px;min-width:0}
main h2{font-size:23px;margin:44px 0 14px;padding:10px 0 8px;border-bottom:2px solid var(--line);scroll-margin-top:16px}
main h2:first-of-type{margin-top:0}
main h3{font-size:17px;margin:26px 0 8px;color:#1E293B}
main p{margin:10px 0}
main a{color:#B45309}
main strong{color:#0B1220}
main hr{border:none;border-top:1px dashed var(--line);margin:30px 0}
main blockquote{margin:16px 0;padding:12px 18px;background:#FFFBEB;border-left:4px solid var(--acc);border-radius:0 10px 10px 0;color:#78350F}
main blockquote p{margin:4px 0}
main ul,main ol{padding-left:24px}
main li{margin:4px 0}
table{border-collapse:collapse;width:100%;margin:16px 0;font-size:13.4px;display:block;overflow-x:auto}
th{background:#0F172A;color:#F8FAFC;text-align:left;padding:9px 12px;font-weight:600;white-space:nowrap}
td{padding:8px 12px;border-bottom:1px solid var(--line);vertical-align:top}
tbody tr:nth-child(even){background:#F8FAFC}
tbody tr:hover{background:#FEF3C7}
code{font-family:Consolas,'Cascadia Code',Menlo,monospace;font-size:12.8px;background:#EEF2F7;border:1px solid var(--line);border-radius:5px;padding:1px 6px;color:#9A3412}
pre{background:var(--code);border-radius:12px;padding:18px 20px;overflow-x:auto;margin:16px 0;border:1px solid #1E293B}
pre code{background:none;border:none;color:#D7E3EE;padding:0;font-size:12.6px;line-height:1.55}
figure{margin:22px 0;padding:14px;border:1px solid var(--line);border-radius:14px;background:#FDFDFD;box-shadow:0 1px 4px rgba(15,23,42,.06)}
figure svg{width:100%;height:auto;display:block}
figcaption{margin-top:10px;text-align:center;font-size:12px;color:var(--mut);letter-spacing:.3px}
.footer{max-width:1240px;margin:0 auto 40px;padding:0 24px;color:var(--mut);font-size:12px}
@media(max-width:980px){.wrap{grid-template-columns:1fr}nav.toc{position:static;max-height:none}main{padding:24px 20px}}
@media print{.hero{background:#0F172A!important;-webkit-print-color-adjust:exact}nav.toc{display:none}.wrap{grid-template-columns:1fr}main{border:none}}
"""

def inline_figures(html: str) -> str:
    def repl(m):
        alt, src = m.group("alt"), m.group("src")
        path = os.path.join(ROOT, "docs", src)
        if not os.path.exists(path):
            return m.group(0)
        svg = open(path, encoding="utf-8").read()
        svg = svg.replace("<svg ", '<svg role="img" aria-label="%s" ' % alt, 1)
        return f"<figure>{svg}<figcaption>{alt}</figcaption></figure>"
    # markdown'ın ürettiği img etiketlerini (p içinde) yakala
    pat = re.compile(r'<p><img alt="(?P<alt>[^"]*)" src="(?P<src>figures/[^"]+\.svg)"\s*/?></p>')
    return pat.sub(repl, html)

def main():
    text = open(MD, encoding="utf-8").read()
    body_md = text.split("\n---\n", 1)[1]  # başlık+meta hero'da gösteriliyor
    md = markdown.Markdown(extensions=["tables", "fenced_code", "toc", "sane_lists"],
                           extension_configs={"toc": {"toc_depth": "2-3"}})
    body = md.convert(body_md)
    body = inline_figures(body)
    toc = md.toc

    html = f"""<!DOCTYPE html>
<html lang="tr">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>RotaİST — Tasarım Planı v1.0</title>
<style>{CSS}</style>
</head>
<body>
<header class="hero"><div class="hero-in">
<h1>Rota<span>İST</span> — Tasarım Planı</h1>
<p class="sub">Kent İçi Rota ve Hat Planlayıcı · Veri Yapıları Final Projesi · Konu 1 (Graf + Kuyruk + Arama)</p>
<div class="badges">
<span class="badge hot">v1.0 · onaya hazır</span><span class="badge">C++17 · tek dil</span><span class="badge">2 kişilik ekip</span>
<span class="badge">CLI + GUI (SFML/ImGui)</span><span class="badge">JSON/CSV I/O</span><span class="badge">1 Aralık 2026</span>
</div>
<div class="stats">
<div class="stat"><b>46</b><i>durak</i></div>
<div class="stat"><b>9</b><i>hat · 3 ulaşım modu</i></div>
<div class="stat"><b>66</b><i>durum düğümü</i></div>
<div class="stat"><b>162</b><i>durum kenarı</i></div>
<div class="stat"><b>16</b><i>aktarma durağı</i></div>
<div class="stat"><b>4</b><i>rota modu</i></div>
<div class="stat"><b>6</b><i>geliştirme fazı</i></div>
</div>
</div></header>
<div class="wrap">
<nav class="toc"><p class="toc-title">İÇİNDEKİLER</p>{toc}</nav>
<main>{body}</main>
</div>
<p class="footer">RotaİST · Bu belge bağımsızdır (çevrimdışı açılır) · Kaynak: docs/TASARIM_PLANI.md · Şemalar: docs/figures/</p>
</body>
</html>"""
    with open(OUT, "w", encoding="utf-8") as f:
        f.write(html)
    print(f"yazıldı: {OUT} ({os.path.getsize(OUT)//1024} KB)")

if __name__ == "__main__":
    main()
