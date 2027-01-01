#!/usr/bin/env python3
"""Package the control panel as one offline S3 response."""

import argparse
from base64 import b64encode
from hashlib import sha256
from pathlib import Path
import re

from build_management import ROOT, render_header

WEB = ROOT / "web/control-panel"
DIST = WEB / "dist"
HEADER = ROOT / "firmware/piano_glint/src/control_panel_ui.h"
LICENSES = WEB / "THIRD_PARTY_LICENSES.md"


def inline_asset(page, output, extension, pattern, wrap):
    """Admit only the single local asset emitted for this entry point."""
    assets = list((output / "assets").glob(f"*.{extension}"))
    if len(assets) != 1:
        raise ValueError(f"Expected one {extension} asset, found {len(assets)}")
    asset = assets[0]
    ref = re.escape(f"/assets/{asset.name}")
    source = asset.read_text(encoding="utf-8")
    if re.search(rf"</{('script' if extension == 'js' else 'style')}", source, re.I):
        raise ValueError(f"Unsafe closing tag in generated {asset.name}")
    page, count = re.subn(pattern.format(ref=ref), lambda match: wrap(source), page)
    if count != 1:
        raise ValueError(f"Could not inline {asset.name}")
    return page, source


def offline_page(output):
    page = (output / "index.html").read_text(encoding="utf-8")
    page, _ = inline_asset(
        page, output, "js",
        r'<script\b[^>]*\bsrc="{ref}"[^>]*></script>',
        lambda text: f'<script type="module">{text}</script>',
    )
    page, _ = inline_asset(
        page, output, "css",
        r'<link\b[^>]*\bhref="{ref}"[^>]*>',
        lambda text: f"<style>{text}</style>",
    )
    if re.search(r'<(?:script|link)\b[^>]*(?:src|href)=', page):
        raise ValueError("The control panel must run without external assets")
    # Hash every inline script in the final document: the compiled module plus
    # the early language/theme bootstraps in index.html. Missing one would let
    # the browser block it before Vue can correct the theme or locale.
    bodies = re.findall(r"<script\b[^>]*>(.*?)</script>", page, re.S | re.I)
    if len(bodies) < 3:
        raise ValueError("Expected the language, theme, and compiled inline scripts")
    digests = " ".join(
        "'sha256-" + b64encode(sha256(body.encode("utf-8")).digest()).decode("ascii") + "'"
        for body in bodies
    )
    # Naive UI positions overlays with inline styles. Only the inline scripts
    # listed above are allowed to execute. The device also validates API mutations.
    policy = (f"default-src 'none'; script-src {digests}; "
              "style-src 'unsafe-inline'; connect-src 'self'; img-src data:; "
              "base-uri 'none'; form-action 'none'")
    meta = f'<meta http-equiv="Content-Security-Policy" content="{policy}">'
    if page.count("<head>") != 1:
        raise ValueError("Expected exactly one document head")
    if page.count('<meta charset="utf-8">') != 1:
        raise ValueError("Expected exactly one UTF-8 charset declaration")
    # The encoding declaration stays within the first 1024 bytes, and the
    # policy must precede every script it governs.
    page = page.replace('<meta charset="utf-8">', '<meta charset="utf-8">\n  ' + meta, 1)
    if page.index(meta) > page.index("<script"):
        raise ValueError("CSP meta must precede every inline script")
    return page


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    try:
        page = offline_page(DIST)
        outputs = {
            HEADER: render_header(page, symbol="controlPanelPage", generator="tools/build_control_panel.py"),
            LICENSES: (DIST / "third-party-licenses.md").read_text(encoding="utf-8"),
        }
    except (OSError, ValueError) as error:
        parser.exit(1, f"{error}. Run pnpm --dir web/control-panel build first.\n")
    for path, content in outputs.items():
        if args.check:
            if not path.exists() or path.read_text(encoding="utf-8") != content:
                parser.exit(1, f"{path.name} is stale. Run tools/build_control_panel.py.\n")
        else:
            path.write_text(content, encoding="utf-8")


if __name__ == "__main__":
    main()
