#!/usr/bin/env python3
"""Mail 6's (OS X 10.8) own pictures for Mail's 10.8 and Mavericks designs,
from apple-art/mountain-lion (the installer's Mail.app; the flag of
Mavericks from apple-art/mavericks-png; Mail 12's toolbar from
apple-art/mojave-png):

    python3 make-art.py ../../../apple-art

writes art/ (1x and @2x) and art.qrc. Toolbar glyphs are PDF templates,
drawn here with pdftocairo (poppler-utils) at 72 and 144 dpi; the app tints
them as Mail does. Mailbox icons are the sidebar's templates.
"""
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
OUT = HERE / "art"

TOOLBAR = {
    "tb-getmail": "TB_Get_MailTemplate",
    "tb-delete": "TB_Delete_Fullscreen",
    "tb-junk": "TB_JunkTemplate",
    "tb-notjunk": "TB_NotJunkTemplate",
    "tb-reply": "TB_ReplyTemplate",
    "tb-replyall": "TB_Reply_AllTemplate",
    "tb-forward": "TB_ForwardTemplate",
    "tb-archive": "TB_ArchiveTemplate",
    "tb-attach": "TB_AttachTemplate",
    "tb-fonts": "TB_FontsTemplate",
    "tb-send": "TB_Send_Fullscreen",
    "tb-sidebar": "TB_SidebarTemplate",
    "tb-stationery": "TB_StationeryTemplate",
}
MOJAVE = {
    "moj-tb-getmail": "TB_Get_MailTemplate",
    "moj-tb-reply": "TB_ReplyTemplate",
    "moj-tb-replyall": "TB_Reply_AllTemplate",
    "moj-tb-forward": "TB_ForwardTemplate",
    "moj-tb-archive": "TB_ArchiveTemplate",
    "moj-tb-junk": "TB_Junk",
    "moj-tb-move": "TB_MoveTemplate",
}
MOJAVE_SIDEBAR = {
    "moj-box-inbox": "SidebarInbox", "moj-box-drafts": "SidebarDrafts", "moj-box-sent": "SidebarSent",
    "moj-box-trash": "SidebarTrash", "moj-box-junk": "SidebarJunk", "moj-box-archive": "SidebarArchive",
    "moj-box-outbox": "SidebarOutbox", "moj-box-flags": "SidebarFlag", "moj-folder": "SidebarFolder",
    "moj-smart": "SidebarSmartFolder", "moj-vip": "SidebarVIP",
}
PICTURES = {
    "box-inbox": "InMailboxTemplate",
    "box-drafts": "DraftsMailboxTemplate",
    "box-sent": "SentMailboxTemplate",
    "box-trash": "TrashMailboxTemplate",
    "box-junk": "JunkMailboxTemplate",
    "box-archive": "ArchiveMailboxTemplate",
    "box-outbox": "ToBeDeliveredMailboxTemplate",
    "box-flags": "FlagsMailboxTemplate",
    "folder": "NormalMailboxTemplate",
    "unread": "unread",
    "flag": "flagged-0",
    "attachment": "attachment",
    "junk-mark": "junkMailFlag",
}


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    resources = Path(sys.argv[1]) / "mountain-lion/Applications/Mail.app/Contents/Resources"
    if not resources.is_dir():
        sys.exit(f"make-art: {resources} is missing")
    shutil.rmtree(OUT, ignore_errors=True)
    OUT.mkdir()
    for ours, theirs in TOOLBAR.items():
        for dpi, suffix in ((72, ""), (144, "@2x")):
            subprocess.run(["pdftocairo", "-png", "-transp", "-singlefile", "-r", str(dpi),
                            str(resources / f"{theirs}.pdf"), str(OUT / f"{ours}{suffix}")], check=True)
    for ours, theirs in PICTURES.items():
        for suffix in ("", "@2x"):
            source = resources / f"{theirs}{suffix}.png"
            if source.exists():
                shutil.copy(source, OUT / f"{ours}{suffix}.png")
    mav = Path(sys.argv[1]) / "mavericks-png/Applications/Mail.app/Contents/Resources"
    for suffix in ("", "@2x"):
        source = mav / f"flagged-0{suffix}.png"
        if source.exists():
            shutil.copy(source, OUT / f"flag-mavericks{suffix}.png")
    moj = Path(sys.argv[1]) / "mojave-png/Applications/Mail.app/Contents/Resources/Assets.car/look-0"
    for ours, theirs in MOJAVE.items():
        for found, suffix in ((f"{theirs}-000.png", ""), (f"{theirs}-001@2x.png", "@2x"), (f"{theirs}-002@2x.png", "@2x")):
            if (moj / found).exists():
                shutil.copy(moj / found, OUT / f"{ours}{suffix}.png")
    mojres = Path(sys.argv[1]) / "mojave-png/Applications/Mail.app/Contents/Resources"
    for ours, theirs in MOJAVE_SIDEBAR.items():
        if (mojres / f"{theirs}.png").exists():
            shutil.copy(mojres / f"{theirs}.png", OUT / f"{ours}@2x.png")
    names = sorted(p.name for p in OUT.iterdir())
    lines = ['<RCC>', '    <qresource prefix="/mail-art">']
    lines += [f'        <file alias="{n}">art/{n}</file>' for n in names]
    lines += ['    </qresource>', '</RCC>', '']
    (HERE / "art.qrc").write_text("\n".join(lines))
    print(f"{len(names)} pictures in {OUT}")


main()
