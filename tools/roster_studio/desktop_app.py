"""Standalone Native Desktop GUI for Ultimate No Mercy — Custom Story Creator & Roster Browser.

Pure Python standard-library tkinter/ttk desktop application (zero web server, zero browser,
zero external dependencies). Directly uses Studio, validators, story_prompt, and caw_schema
in-process for fast, safe atomic writes with automatic backups.
"""
from __future__ import annotations

import copy
import ctypes
import json
import math
import os
import queue
import re
import sys
import threading
import tkinter as tk
from tkinter import filedialog, messagebox, ttk
from typing import Any, Dict, List, Optional, Tuple

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

import caw_schema as S  # noqa: E402
import server as SRV  # noqa: E402
import story_prompt as SP  # noqa: E402
import validators as V  # noqa: E402


# Dark Attitude-Era studio palette (matches tools/mod_importer/app.py)
BG = "#14161B"
PANEL = "#1C1F26"
CARD = "#242833"
INPUT_BG = "#101217"
BORDER = "#313746"
FG = "#E8ECF4"
MUTED = "#98A2B3"
ACCENT = "#D93829"
ACCENT_HOVER = "#F04838"
GREEN = "#2ECC71"
AMBER = "#F59E0B"
BLUE = "#3B82F6"
PURPLE = "#8B5CF6"


def _bind_mousewheel(widget: tk.Widget, canvas: tk.Canvas) -> None:
    def _on_wheel(ev):
        delta = -1 if ev.delta > 0 else 1
        canvas.yview_scroll(delta * 3, "units")

    widget.bind("<Enter>", lambda _e: canvas.bind_all("<MouseWheel>", _on_wheel))
    widget.bind("<Leave>", lambda _e: canvas.unbind_all("<MouseWheel>"))


class ScrollableFrame(ttk.Frame):
    """Vertical scrollable container for dense native forms."""

    def __init__(self, parent, bg: str = PANEL):
        super().__init__(parent, style="Panel.TFrame")
        self.canvas = tk.Canvas(self, bg=bg, highlightthickness=0, bd=0)
        self.vbar = ttk.Scrollbar(self, orient="vertical", command=self.canvas.yview)
        self.inner = ttk.Frame(self.canvas, style="Panel.TFrame")
        self.inner.bind(
            "<Configure>",
            lambda _e: self.canvas.configure(scrollregion=self.canvas.bbox("all")),
        )
        self._win_id = self.canvas.create_window((0, 0), window=self.inner, anchor="nw")
        self.canvas.configure(yscrollcommand=self.vbar.set)
        self.canvas.bind(
            "<Configure>",
            lambda e: self.canvas.itemconfigure(self._win_id, width=e.width),
        )
        self.canvas.pack(side="left", fill="both", expand=True)
        self.vbar.pack(side="right", fill="y")
        _bind_mousewheel(self.inner, self.canvas)


class WrestlerPickerDialog(tk.Toplevel):
    """Searchable Wrestler + Attire (1-4) + optional Player/CPU control picker."""

    def __init__(
        self,
        parent: tk.Misc,
        catalog: Dict[str, Any],
        cast_roles: List[str],
        *,
        allow_roles: bool = True,
        allow_control: bool = False,
        initial_who: str = "",
        initial_attire: int = 1,
        initial_control: str = "",
        title: str = "Pick Wrestler / Attire",
    ):
        super().__init__(parent)
        self.title(title)
        self.geometry("760x560")
        self.minsize(640, 460)
        self.configure(bg=BG)
        self.transient(parent)
        self.grab_set()

        self.catalog = catalog
        self.cast_roles = list(cast_roles)
        self.allow_roles = allow_roles
        self.allow_control = allow_control
        self.result: Optional[Dict[str, Any]] = None
        self._filtered: List[Dict[str, Any]] = []

        # Top search / pack filter bar
        top = ttk.Frame(self, style="Panel.TFrame", padding=(12, 10))
        top.pack(fill="x")
        ttk.Label(top, text="Search:", style="Panel.TLabel").pack(side="left")
        self.q_var = tk.StringVar()
        self.q_var.trace_add("write", lambda *_: self._refresh_list())
        q_ent = tk.Entry(
            top, textvariable=self.q_var, bg=INPUT_BG, fg=FG,
            insertbackground=FG, relief="flat", font=("Segoe UI", 10), width=28
        )
        q_ent.pack(side="left", padx=(6, 12), ipady=4)

        ttk.Label(top, text="Game / Pack:", style="Panel.TLabel").pack(side="left")
        sources = ["All Games / Packs"]
        if allow_roles:
            sources.append("Story Roles")
        sources.extend(catalog.get("sources") or [])
        self.src_var = tk.StringVar(value=sources[0])
        src_cb = ttk.Combobox(top, textvariable=self.src_var, values=sources, state="readonly", width=26)
        src_cb.pack(side="left", padx=(6, 0))
        src_cb.bind("<<ComboboxSelected>>", lambda _e: self._refresh_list())

        # Main list
        mid = ttk.Frame(self, style="TFrame", padding=(12, 8))
        mid.pack(fill="both", expand=True)
        cols = ("name", "sid", "source", "attires")
        self.tree = ttk.Treeview(mid, columns=cols, show="headings", selectmode="browse")
        self.tree.heading("name", text="Name")
        self.tree.heading("sid", text="ID / Role")
        self.tree.heading("source", text="Game / Pack")
        self.tree.heading("attires", text="Attire Labels")
        self.tree.column("name", width=190)
        self.tree.column("sid", width=160)
        self.tree.column("source", width=160)
        self.tree.column("attires", width=200)
        sb = ttk.Scrollbar(mid, orient="vertical", command=self.tree.yview)
        self.tree.configure(yscrollcommand=sb.set)
        self.tree.pack(side="left", fill="both", expand=True)
        sb.pack(side="right", fill="y")
        self.tree.bind("<<TreeviewSelect>>", lambda _e: self._on_select())
        self.tree.bind("<Double-1>", lambda _e: self._confirm())

        # Bottom attire + control + buttons
        bot = ttk.Frame(self, style="Panel.TFrame", padding=(12, 10))
        bot.pack(fill="x")
        ttk.Label(bot, text="Selected ID:", style="Panel.TLabel").pack(side="left")
        self.who_var = tk.StringVar(value=initial_who)
        tk.Entry(
            bot, textvariable=self.who_var, bg=INPUT_BG, fg=FG,
            insertbackground=FG, relief="flat", font=("Consolas", 10), width=22
        ).pack(side="left", padx=(6, 12), ipady=3)

        ttk.Label(bot, text="Attire:", style="Panel.TLabel").pack(side="left")
        self.attire_var = tk.StringVar(value=f"Attire {max(1, min(4, initial_attire))}")
        self.attire_cb = ttk.Combobox(
            bot, textvariable=self.attire_var,
            values=["Default (1)", "Attire 1", "Attire 2", "Attire 3", "Attire 4"],
            state="readonly", width=18,
        )
        self.attire_cb.pack(side="left", padx=(6, 12))

        self.ctrl_var = tk.StringVar(value=initial_control)
        if allow_control:
            ttk.Label(bot, text="Control:", style="Panel.TLabel").pack(side="left")
            ttk.Combobox(
                bot, textvariable=self.ctrl_var,
                values=["", "player", "cpu", "p1", "p2", "p3", "p4"],
                state="readonly", width=9,
            ).pack(side="left", padx=(6, 12))

        ttk.Button(bot, text="Cancel", style="Secondary.TButton", command=self.destroy).pack(side="right")
        ttk.Button(bot, text="Select", style="Accent.TButton", command=self._confirm).pack(side="right", padx=(0, 8))

        self._refresh_list()
        q_ent.focus_set()

    def _refresh_list(self) -> None:
        q = self.q_var.get().strip().lower()
        src = self.src_var.get()
        rows: List[Dict[str, Any]] = []
        if self.allow_roles and src in ("All Games / Packs", "Story Roles"):
            for role in list(S.STORY_BASE_ROLES) + [r for r in self.cast_roles if r not in S.STORY_BASE_ROLES]:
                if not q or q in role.lower():
                    rows.append({
                        "name": f"<{role.upper()}>",
                        "sid": role,
                        "source_game": "Story Role",
                        "attires": [{"attire": i, "label": f"Attire {i}"} for i in range(1, 5)],
                    })
        if src != "Story Roles":
            for w in self.catalog.get("wrestlers") or []:
                if src != "All Games / Packs" and w.get("source_game") != src:
                    continue
                if q:
                    hay = f"{w.get('name', '')} {w.get('sid', '')} {w.get('source_game', '')} {' '.join(w.get('groups') or [])}".lower()
                    if q not in hay:
                        continue
                rows.append(w)
        self._filtered = rows[:500]
        self.tree.delete(*self.tree.get_children())
        for idx, w in enumerate(self._filtered):
            albl = ", ".join(f"{a['attire']}:{a['label']}" for a in (w.get("attires") or [])[:4])
            self.tree.insert("", "end", iid=str(idx), values=(w.get("name", ""), w.get("sid", ""), w.get("source_game", ""), albl))

    def _on_select(self) -> None:
        sel = self.tree.selection()
        if not sel:
            return
        w = self._filtered[int(sel[0])]
        self.who_var.set(w["sid"])
        attires = w.get("attires") or [{"attire": i, "label": f"Attire {i}"} for i in range(1, 5)]
        vals = ["Default (1)"] + [f"{a['attire']} — {a['label']}" for a in attires]
        self.attire_cb.configure(values=vals)
        self.attire_var.set(vals[0])

    def _confirm(self) -> None:
        who = self.who_var.get().strip()
        if not who:
            messagebox.showwarning("Pick Wrestler", "Select or enter a wrestler ID or role.", parent=self)
            return
        av = self.attire_var.get()
        attire = 0
        m = re.match(r"^(?:Attire\s+)?([1-4])\b", av)
        if m:
            attire = int(m.group(1))
        self.result = {"who": who, "attire": attire, "control": self.ctrl_var.get().strip()}
        self.destroy()


class ArenaPickerDialog(tk.Toplevel):
    """Searchable installed Arena picker with Titantron / Stage Callout indicators."""

    def __init__(self, parent: tk.Misc, catalog: Dict[str, Any], initial: str = "raw is war"):
        super().__init__(parent)
        self.title("Pick Installed Arena")
        self.geometry("700x520")
        self.minsize(580, 420)
        self.configure(bg=BG)
        self.transient(parent)
        self.grab_set()

        self.catalog = catalog
        self.result: Optional[str] = None
        self._filtered: List[Dict[str, Any]] = []

        top = ttk.Frame(self, style="Panel.TFrame", padding=(12, 10))
        top.pack(fill="x")
        ttk.Label(top, text="Search:", style="Panel.TLabel").pack(side="left")
        self.q_var = tk.StringVar()
        self.q_var.trace_add("write", lambda *_: self._refresh())
        q_ent = tk.Entry(
            top, textvariable=self.q_var, bg=INPUT_BG, fg=FG,
            insertbackground=FG, relief="flat", font=("Segoe UI", 10), width=26,
        )
        q_ent.pack(side="left", padx=(6, 12), ipady=4)

        ttk.Label(top, text="Pack:", style="Panel.TLabel").pack(side="left")
        groups = ["All Arenas"] + list(catalog.get("arena_groups") or [])
        self.grp_var = tk.StringVar(value=groups[0])
        cb = ttk.Combobox(top, textvariable=self.grp_var, values=groups, state="readonly", width=26)
        cb.pack(side="left", padx=(6, 0))
        cb.bind("<<ComboboxSelected>>", lambda _e: self._refresh())

        mid = ttk.Frame(self, style="TFrame", padding=(12, 8))
        mid.pack(fill="both", expand=True)
        cols = ("name", "key", "group", "tron")
        self.tree = ttk.Treeview(mid, columns=cols, show="headings", selectmode="browse")
        self.tree.heading("name", text="Arena Name")
        self.tree.heading("key", text="Canonical ID")
        self.tree.heading("group", text="Source / Pack")
        self.tree.heading("tron", text="Titantron")
        self.tree.column("name", width=200)
        self.tree.column("key", width=180)
        self.tree.column("group", width=155)
        self.tree.column("tron", width=110)
        sb = ttk.Scrollbar(mid, orient="vertical", command=self.tree.yview)
        self.tree.configure(yscrollcommand=sb.set)
        self.tree.pack(side="left", fill="both", expand=True)
        sb.pack(side="right", fill="y")
        self.tree.bind("<<TreeviewSelect>>", lambda _e: self._on_sel())
        self.tree.bind("<Double-1>", lambda _e: self._confirm())

        bot = ttk.Frame(self, style="Panel.TFrame", padding=(12, 10))
        bot.pack(fill="x")
        ttk.Label(bot, text="Arena Key:", style="Panel.TLabel").pack(side="left")
        self.val_var = tk.StringVar(value=initial)
        tk.Entry(
            bot, textvariable=self.val_var, bg=INPUT_BG, fg=FG,
            insertbackground=FG, relief="flat", font=("Consolas", 10), width=32,
        ).pack(side="left", padx=(6, 10), ipady=3)
        ttk.Button(bot, text="Cancel", style="Secondary.TButton", command=self.destroy).pack(side="right")
        ttk.Button(bot, text="Use Arena", style="Accent.TButton", command=self._confirm).pack(side="right", padx=(0, 8))

        self._refresh()
        q_ent.focus_set()

    def _refresh(self) -> None:
        q = self.q_var.get().strip().lower()
        grp = self.grp_var.get()
        rows = []
        for a in self.catalog.get("arenas") or []:
            if grp != "All Arenas" and a.get("group") != grp:
                continue
            sid = a.get("sid") or a.get("key") or ""
            if q and q not in f"{a.get('name', '')} {sid} {a.get('group', '')}".lower():
                continue
            rows.append(a)
        self._filtered = rows
        self.tree.delete(*self.tree.get_children())
        for idx, a in enumerate(rows):
            sid = a.get("sid") or a.get("key") or ""
            tron = "Titantron" if a.get("has_titantron") else "Stage Callout (No Tron)"
            self.tree.insert("", "end", iid=str(idx), values=(a.get("name", ""), sid, a.get("group", ""), tron))

    def _on_sel(self) -> None:
        sel = self.tree.selection()
        if sel:
            row = self._filtered[int(sel[0])]
            self.val_var.set(row.get("sid") or row.get("key") or "")

    def _confirm(self) -> None:
        v = self.val_var.get().strip()
        if v:
            self.result = v
        self.destroy()


class AIPromptDialog(tk.Toplevel):
    """On-demand AI Story Authoring Prompt generator with content filters, Copy, and Save .md."""

    def __init__(self, parent: tk.Misc, studio: SRV.Studio, catalog: Dict[str, Any]):
        super().__init__(parent)
        self.title("Generate AI Story Prompt")
        self.geometry("940x680")
        self.minsize(780, 560)
        self.configure(bg=BG)
        self.transient(parent)
        self.grab_set()
        self.studio = studio
        # Always refresh the live installed catalog when opening the AI Prompt dialog
        # so newly imported/custom arenas and wrestlers appear immediately.
        try:
            self.catalog = studio.story_catalog()
        except Exception:
            self.catalog = catalog
        catalog = self.catalog
        self._last_prompt = ""

        # Top filter controls
        top = ttk.Frame(self, style="Panel.TFrame", padding=(12, 10))
        top.pack(fill="x")
        self.inc_all_var = tk.BooleanVar(value=True)
        ttk.Checkbutton(
            top,
            text="Include ALL installed wrestlers, attires, arenas, and match types",
            variable=self.inc_all_var,
            command=self._toggle_filters,
        ).pack(side="left")
        ttk.Button(top, text="Generate Prompt", style="Accent.TButton", command=self._generate).pack(side="right")

        # Filter multi-select lists
        self.filter_frame = ttk.Frame(self, style="Panel.TFrame", padding=(12, 4))
        self.filter_frame.pack(fill="x")

        def _make_lbox(col: int, heading: str, items: List[str]) -> tk.Listbox:
            box = ttk.Frame(self.filter_frame, style="Panel.TFrame")
            box.grid(row=0, column=col, sticky="nsew", padx=(0 if col == 0 else 8, 0))
            self.filter_frame.columnconfigure(col, weight=1)
            ttk.Label(box, text=heading, style="Muted.TLabel").pack(anchor="w")
            lb = tk.Listbox(
                box, selectmode="extended", exportselection=False, height=5,
                bg=INPUT_BG, fg=FG, selectbackground=ACCENT, selectforeground="#FFFFFF",
                highlightthickness=1, highlightbackground=BORDER, relief="flat", font=("Segoe UI", 9),
            )
            for it in items:
                lb.insert("end", it)
            lb.pack(fill="both", expand=True, pady=(2, 4))
            return lb

        self.lb_sources = _make_lbox(0, "Games / Packs (Wrestlers)", catalog.get("sources") or [])
        self.lb_groups = _make_lbox(1, "Roster Groups / Factions", catalog.get("groups") or [])
        self.lb_arenas = _make_lbox(2, "Arena Packs", catalog.get("arena_groups") or [])
        self.lb_matches = _make_lbox(3, "Match Types", [m["id"] for m in (catalog.get("match_modes") or [])])

        # Preview box
        mid = ttk.Frame(self, style="TFrame", padding=(12, 6))
        mid.pack(fill="both", expand=True)
        self.stats_var = tk.StringVar(value="Click 'Generate Prompt' to build a tailored prompt from your installed content.")
        ttk.Label(mid, textvariable=self.stats_var, style="Sub.TLabel").pack(anchor="w", pady=(0, 4))
        self.txt = tk.Text(
            mid, bg=INPUT_BG, fg=FG, insertbackground=FG, wrap="word",
            font=("Consolas", 9), relief="flat", highlightthickness=1, highlightbackground=BORDER,
        )
        sb = ttk.Scrollbar(mid, orient="vertical", command=self.txt.yview)
        self.txt.configure(yscrollcommand=sb.set)
        self.txt.pack(side="left", fill="both", expand=True)
        sb.pack(side="right", fill="y")

        bot = ttk.Frame(self, style="Panel.TFrame", padding=(12, 10))
        bot.pack(fill="x")
        ttk.Button(bot, text="Copy Prompt to Clipboard", style="Accent.TButton", command=self._copy).pack(side="left")
        ttk.Button(bot, text="Save as .md File...", style="Secondary.TButton", command=self._save_md).pack(side="left", padx=(8, 0))
        ttk.Button(bot, text="Close", style="Secondary.TButton", command=self.destroy).pack(side="right")

        self._toggle_filters()
        self._generate()

    def _toggle_filters(self) -> None:
        state = "disabled" if self.inc_all_var.get() else "normal"
        for lb in (self.lb_sources, self.lb_groups, self.lb_arenas, self.lb_matches):
            lb.configure(state=state)

    def _generate(self) -> None:
        # Refresh arena/wrestler filter lists if new content was added while dialog stayed open.
        try:
            fresh = self.studio.story_catalog()
            if fresh and fresh.get("arena_groups") != self.catalog.get("arena_groups"):
                self.catalog = fresh
                prev_state = str(self.lb_arenas.cget("state"))
                self.lb_arenas.configure(state="normal")
                self.lb_arenas.delete(0, "end")
                for it in (fresh.get("arena_groups") or []):
                    self.lb_arenas.insert("end", it)
                self.lb_arenas.configure(state=prev_state)
        except Exception:
            pass
        inc_all = self.inc_all_var.get()
        filters: Dict[str, Any] = {"include_all": inc_all}
        if not inc_all:
            filters["sources"] = [self.lb_sources.get(i) for i in self.lb_sources.curselection()]
            filters["groups"] = [self.lb_groups.get(i) for i in self.lb_groups.curselection()]
            filters["arena_groups"] = [self.lb_arenas.get(i) for i in self.lb_arenas.curselection()]
            filters["match_types"] = [self.lb_matches.get(i) for i in self.lb_matches.curselection()]
        res = self.studio.generate_story_prompt(filters)
        self._last_prompt = res.get("prompt") or ""
        st = res.get("stats") or {}
        self.stats_var.set(
            f"Generated prompt: {st.get('wrestlers', 0)} wrestlers, {st.get('arenas', 0)} arenas, "
            f"{st.get('match_modes', 0)} match types ({len(self._last_prompt):,} chars)"
        )
        self.txt.delete("1.0", "end")
        self.txt.insert("1.0", self._last_prompt)

    def _copy(self) -> None:
        if not self._last_prompt:
            return
        self.clipboard_clear()
        self.clipboard_append(self._last_prompt)
        self.stats_var.set(self.stats_var.get() + "  — Copied to clipboard!")

    def _save_md(self) -> None:
        if not self._last_prompt:
            return
        p = filedialog.asksaveasfilename(
            parent=self,
            title="Save AI Story Prompt",
            defaultextension=".md",
            initialfile="AI_STORY_PROMPT.md",
            filetypes=[("Markdown", "*.md"), ("Text", "*.txt"), ("All files", "*.*")],
        )
        if not p:
            return
        with open(p, "w", encoding="utf-8", newline="\n") as f:
            f.write(self._last_prompt)
        messagebox.showinfo("Saved", f"Saved AI Story Prompt to:\n{p}", parent=self)


class ImportStoryDialog(tk.Toplevel):
    """Paste or load a Story JSON file, validate it against the live install, and save to stories/."""

    def __init__(self, parent: tk.Misc, studio: SRV.Studio):
        super().__init__(parent)
        self.title("Import & Validate Custom Story JSON")
        self.geometry("860x640")
        self.minsize(720, 520)
        self.configure(bg=BG)
        self.transient(parent)
        self.grab_set()
        self.studio = studio
        self.saved_path: Optional[str] = None

        top = ttk.Frame(self, style="Panel.TFrame", padding=(12, 10))
        top.pack(fill="x")
        ttk.Button(top, text="Load .json File...", style="Secondary.TButton", command=self._load_file).pack(side="left")
        ttk.Button(top, text="Paste from Clipboard", style="Secondary.TButton", command=self._paste_clip).pack(side="left", padx=(8, 0))
        ttk.Button(top, text="Validate Now", style="Accent.TButton", command=self._validate).pack(side="right")

        mid = ttk.Frame(self, style="TFrame", padding=(12, 6))
        mid.pack(fill="both", expand=True)
        ttk.Label(mid, text="Story JSON:", style="Sub.TLabel").pack(anchor="w")
        self.txt = tk.Text(
            mid, height=16, bg=INPUT_BG, fg=FG, insertbackground=FG, wrap="none",
            font=("Consolas", 9), relief="flat", highlightthickness=1, highlightbackground=BORDER,
        )
        sb = ttk.Scrollbar(mid, orient="vertical", command=self.txt.yview)
        self.txt.configure(yscrollcommand=sb.set)
        self.txt.pack(side="left", fill="both", expand=True)
        sb.pack(side="right", fill="y")

        val_frame = ttk.Frame(self, style="Panel.TFrame", padding=(12, 8))
        val_frame.pack(fill="x")
        self.status_lbl = ttk.Label(val_frame, text="Paste or load a story JSON file and click 'Validate Now'.", style="Panel.TLabel")
        self.status_lbl.pack(anchor="w")
        self.val_txt = tk.Text(
            val_frame, height=6, bg=INPUT_BG, fg=FG, relief="flat",
            font=("Consolas", 9), highlightthickness=1, highlightbackground=BORDER, state="disabled",
        )
        self.val_txt.pack(fill="x", pady=(4, 0))

        bot = ttk.Frame(self, style="Panel.TFrame", padding=(12, 10))
        bot.pack(fill="x")
        ttk.Label(bot, text="Save Filename:", style="Panel.TLabel").pack(side="left")
        self.fname_var = tk.StringVar(value="imported_story")
        tk.Entry(
            bot, textvariable=self.fname_var, bg=INPUT_BG, fg=FG,
            insertbackground=FG, relief="flat", font=("Consolas", 10), width=26,
        ).pack(side="left", padx=(6, 10), ipady=3)
        self.ow_var = tk.BooleanVar(value=False)
        ttk.Checkbutton(bot, text="Overwrite if exists", variable=self.ow_var).pack(side="left")
        ttk.Button(bot, text="Cancel", style="Secondary.TButton", command=self.destroy).pack(side="right")
        ttk.Button(bot, text="Import & Save Story", style="Accent.TButton", command=self._save).pack(side="right", padx=(0, 8))

    def _load_file(self) -> None:
        p = filedialog.askopenfilename(
            parent=self, title="Open Story JSON",
            filetypes=[("JSON files", "*.json"), ("All files", "*.*")],
        )
        if not p:
            return
        with open(p, "r", encoding="utf-8", errors="replace") as f:
            raw = f.read()
        self.txt.delete("1.0", "end")
        self.txt.insert("1.0", raw)
        stem = os.path.splitext(os.path.basename(p))[0]
        if stem:
            self.fname_var.set(stem)
        self._validate()

    def _paste_clip(self) -> None:
        try:
            raw = self.clipboard_get()
        except tk.TclError:
            return
        self.txt.delete("1.0", "end")
        self.txt.insert("1.0", raw)
        self._validate()

    def _validate(self) -> Optional[Dict[str, Any]]:
        raw = self.txt.get("1.0", "end").strip()
        if not raw:
            self.status_lbl.configure(text="Enter or load JSON first.")
            return None
        res = self.studio.import_validate_story({"raw": raw})
        errs = res.get("errors") or []
        warns = res.get("warnings") or []
        subs = res.get("substitutions") or []
        if res.get("ok"):
            self.status_lbl.configure(
                text=f"VALID — 0 errors, {len(warns)} warning(s), {len(subs)} auto-substitution(s).",
                foreground=GREEN,
            )
            data = res.get("data") or {}
            if data.get("title") and self.fname_var.get() == "imported_story":
                slug = re.sub(r"[^a-zA-Z0-9_-]+", "_", data["title"]).strip("_").lower()
                if slug:
                    self.fname_var.set(slug)
        else:
            self.status_lbl.configure(
                text=f"INVALID — {len(errs)} fatal error(s), {len(warns)} warning(s). Fix before saving.",
                foreground=ACCENT_HOVER,
            )
        lines = []
        for e in errs:
            lines.append(f"[ERROR] {e.get('code', '')}: {e.get('message', '')}")
        for w in warns:
            lines.append(f"[WARN]  {w.get('code', '')}: {w.get('message', '')}")
        for s in subs:
            lines.append(f"[SUB]   {s}")
        if not lines:
            lines.append("All schema, wrestler, arena, and branch checks passed cleanly!")
        self.val_txt.configure(state="normal")
        self.val_txt.delete("1.0", "end")
        self.val_txt.insert("1.0", "\n".join(lines))
        self.val_txt.configure(state="disabled")
        return res

    def _save(self) -> None:
        raw = self.txt.get("1.0", "end").strip()
        if not raw:
            messagebox.showwarning("Import Story", "Paste or load a story JSON file first.", parent=self)
            return
        try:
            res = self.studio.import_save_story({
                "raw": raw,
                "filename": self.fname_var.get().strip(),
                "overwrite": self.ow_var.get(),
            })
        except SRV.ApiError as e:
            self._validate()
            messagebox.showerror("Cannot Import Story", e.message, parent=self)
            return
        self.saved_path = res["path"]
        messagebox.showinfo("Imported", f"Saved story to {res['path']}!", parent=self)
        self.destroy()


class NewStoryDialog(tk.Toplevel):
    """Create a brand new starter story JSON in stories/."""

    def __init__(self, parent: tk.Misc):
        super().__init__(parent)
        self.title("New Custom Story")
        self.geometry("460x260")
        self.resizable(False, False)
        self.configure(bg=BG)
        self.transient(parent)
        self.grab_set()
        self.result: Optional[Dict[str, str]] = None

        frm = ttk.Frame(self, style="Panel.TFrame", padding=16)
        frm.pack(fill="both", expand=True)
        frm.columnconfigure(1, weight=1)

        self.title_var = tk.StringVar(value="Attitude Era Gauntlet")
        self.menu_var = tk.StringVar(value="Attitude Gauntlet")
        self.champ_var = tk.StringVar(value="world")
        self.fname_var = tk.StringVar(value="attitude_era_gauntlet")

        rows = [
            ("Story Title:", self.title_var),
            ("Menu Name (max 24):", self.menu_var),
            ("Filename (.json):", self.fname_var),
        ]
        for idx, (lbl, var) in enumerate(rows):
            ttk.Label(frm, text=lbl, style="Panel.TLabel").grid(row=idx, column=0, sticky="w", pady=6)
            tk.Entry(
                frm, textvariable=var, bg=INPUT_BG, fg=FG, insertbackground=FG,
                relief="flat", font=("Segoe UI", 10),
            ).grid(row=idx, column=1, sticky="ew", padx=(10, 0), pady=6, ipady=4)

        ttk.Label(frm, text="Championship:", style="Panel.TLabel").grid(row=3, column=0, sticky="w", pady=6)
        ttk.Combobox(
            frm, textvariable=self.champ_var, values=sorted(S.STORY_BELTS), state="readonly",
        ).grid(row=3, column=1, sticky="ew", padx=(10, 0), pady=6)

        btns = ttk.Frame(frm, style="Panel.TFrame")
        btns.grid(row=4, column=0, columnspan=2, sticky="e", pady=(16, 0))
        ttk.Button(btns, text="Cancel", style="Secondary.TButton", command=self.destroy).pack(side="right")
        ttk.Button(btns, text="Create Story", style="Accent.TButton", command=self._ok).pack(side="right", padx=(0, 8))

    def _ok(self) -> None:
        t = self.title_var.get().strip()
        if not t:
            messagebox.showwarning("New Story", "Please enter a story title.", parent=self)
            return
        self.result = {
            "title": t,
            "menu": (self.menu_var.get().strip() or t)[:S.STORY_MENU_MAX],
            "championship": self.champ_var.get().strip() or "world",
            "filename": self.fname_var.get().strip() or t,
        }
        self.destroy()


class StoryCreatorApp(tk.Tk):
    """Main standalone desktop application for Ultimate No Mercy Custom Story Creator & Roster Browser."""

    def __init__(self, game_dir: str):
        super().__init__()
        self.game_dir = os.path.abspath(game_dir)
        self.studio = SRV.Studio(self.game_dir)

        self.stories_meta: List[Dict[str, Any]] = []
        self.catalog: Dict[str, Any] = {
            "wrestlers": [], "arenas": [], "sources": [], "groups": [],
            "arena_groups": [], "match_modes": [], "belts": sorted(S.STORY_BELTS),
        }
        self.current_path: Optional[str] = None
        self.current_data: Optional[Dict[str, Any]] = None
        self.current_node_id: Optional[str] = None
        self.dirty = False
        self._suppress_sync = False
        self._bg_queue: "queue.Queue[Tuple[str, Any]]" = queue.Queue()
        self._graph_pos: Dict[str, Tuple[float, float]] = {}
        self._drag_node: Optional[str] = None
        self._drag_off: Tuple[float, float] = (0.0, 0.0)

        self.title("Ultimate No Mercy — Custom Story Creator & Roster Studio")
        sw, sh = self.winfo_screenwidth(), self.winfo_screenheight()
        win_w = min(1280, max(980, int(sw * 0.88)))
        win_h = min(820, max(640, int(sh * 0.86)))
        self.geometry(f"{win_w}x{win_h}")
        self.minsize(960, 620)
        self.configure(bg=BG)

        self._setup_style()
        self._build_ui()
        self.bind_all("<Control-s>", lambda _e: self.save_story())
        self.protocol("WM_DELETE_WINDOW", self._on_close)

        self.refresh_stories()
        self._load_catalog_async()
        self.after(100, self._poll_bg_queue)

    def _setup_style(self) -> None:
        st = ttk.Style(self)
        try:
            st.theme_use("clam")
        except Exception:
            pass
        st.configure(".", background=BG, foreground=FG, fieldbackground=INPUT_BG, font=("Segoe UI", 10))
        st.configure("TFrame", background=BG)
        st.configure("Panel.TFrame", background=PANEL)
        st.configure("Card.TFrame", background=CARD)
        st.configure("TLabel", background=BG, foreground=FG)
        st.configure("Panel.TLabel", background=PANEL, foreground=FG)
        st.configure("Card.TLabel", background=CARD, foreground=FG)
        st.configure("Muted.TLabel", background=PANEL, foreground=MUTED, font=("Segoe UI", 9))
        st.configure("Title.TLabel", background=BG, foreground=FG, font=("Segoe UI", 14, "bold"))
        st.configure("Sub.TLabel", background=BG, foreground=MUTED, font=("Segoe UI", 9))
        st.configure("Section.TLabel", background=PANEL, foreground="#FFFFFF", font=("Segoe UI", 11, "bold"))
        st.configure("TCheckbutton", background=PANEL, foreground=FG)
        st.map("TCheckbutton", background=[("active", PANEL)], foreground=[("active", "#FFFFFF")])
        st.configure("TNotebook", background=BG, borderwidth=0)
        st.configure("TNotebook.Tab", background=CARD, foreground=MUTED, padding=(14, 7), font=("Segoe UI", 10, "bold"))
        st.map("TNotebook.Tab", background=[("selected", ACCENT)], foreground=[("selected", "#FFFFFF")])
        st.configure("Accent.TButton", background=ACCENT, foreground="#FFFFFF", padding=(12, 6), font=("Segoe UI", 9, "bold"), borderwidth=0)
        st.map("Accent.TButton", background=[("active", ACCENT_HOVER), ("disabled", "#4A2A28")])
        st.configure("Secondary.TButton", background=CARD, foreground=FG, padding=(10, 6), font=("Segoe UI", 9), borderwidth=0)
        st.map("Secondary.TButton", background=[("active", BORDER)])
        st.configure("TCombobox", fieldbackground=INPUT_BG, background=CARD, foreground=FG, arrowcolor=FG)
        st.map("TCombobox", fieldbackground=[("readonly", INPUT_BG)], selectbackground=[("readonly", INPUT_BG)], selectforeground=[("readonly", FG)])
        st.configure("Treeview", background=INPUT_BG, fieldbackground=INPUT_BG, foreground=FG, rowheight=24, borderwidth=0)
        st.configure("Treeview.Heading", background=CARD, foreground=FG, font=("Segoe UI", 9, "bold"), relief="flat")
        st.map("Treeview", background=[("selected", ACCENT)], foreground=[("selected", "#FFFFFF")])
        st.configure("TPanedwindow", background=BORDER)

    def _build_ui(self) -> None:
        # Header + toolbar bar (two rows so buttons never clip on any DPI/width)
        hdr = ttk.Frame(self, style="TFrame", padding=(14, 10, 14, 6))
        hdr.pack(fill="x")
        ttk.Label(hdr, text="ULTIMATE NO MERCY — CUSTOM STORY CREATOR", style="Title.TLabel").pack(anchor="w")
        self.hdr_sub_var = tk.StringVar(value=f"Game Folder: {self.game_dir}  |  Scanning installed wrestlers & arenas...")
        ttk.Label(hdr, textvariable=self.hdr_sub_var, style="Sub.TLabel").pack(anchor="w")

        btns = ttk.Frame(self, style="TFrame", padding=(14, 0, 14, 8))
        btns.pack(fill="x")
        ttk.Button(btns, text="+ New Story", style="Accent.TButton", command=self.create_new_story).pack(side="left", padx=(0, 6))
        self.btn_save = ttk.Button(btns, text="Save (Ctrl+S)", style="Accent.TButton", command=self.save_story)
        self.btn_save.pack(side="left", padx=(0, 6))
        ttk.Button(btns, text="Import Story JSON...", style="Secondary.TButton", command=self.open_import_dialog).pack(side="left", padx=(0, 6))
        ttk.Button(btns, text="Generate AI Prompt...", style="Secondary.TButton", command=self.open_ai_prompt_dialog).pack(side="left", padx=(0, 6))
        ttk.Button(btns, text="Delete Story", style="Secondary.TButton", command=self.delete_current_story).pack(side="left", padx=(0, 6))
        ttk.Button(btns, text="Refresh", style="Secondary.TButton", command=self.refresh_all).pack(side="left")

        # Main horizontal split
        paned = ttk.PanedWindow(self, orient="horizontal")
        paned.pack(fill="both", expand=True, padx=10, pady=(0, 6))

        # Left sidebar (Stories + Nodes)
        side = ttk.Frame(paned, style="Panel.TFrame", padding=10, width=270)
        paned.add(side, weight=0)

        ttk.Label(side, text="CUSTOM STORIES", style="Section.TLabel").pack(anchor="w")
        self.story_lb = tk.Listbox(
            side, height=10, exportselection=False, bg=INPUT_BG, fg=FG,
            selectbackground=ACCENT, selectforeground="#FFFFFF",
            highlightthickness=1, highlightbackground=BORDER, relief="flat", font=("Segoe UI", 9),
        )
        self.story_lb.pack(fill="x", pady=(4, 12))
        self.story_lb.bind("<<ListboxSelect>>", lambda _e: self._on_story_select())

        ttk.Label(side, text="STORY NODES", style="Section.TLabel").pack(anchor="w")
        nb_bar = ttk.Frame(side, style="Panel.TFrame")
        nb_bar.pack(fill="x", pady=(4, 4))
        ttk.Button(nb_bar, text="+ Node", style="Accent.TButton", command=self.add_node).pack(side="left", padx=(0, 4))
        ttk.Button(nb_bar, text="Dup", style="Secondary.TButton", command=self.duplicate_node).pack(side="left", padx=(0, 4))
        ttk.Button(nb_bar, text="Start", style="Secondary.TButton", command=self.set_start_node).pack(side="left", padx=(0, 4))
        ttk.Button(nb_bar, text="Del", style="Secondary.TButton", command=self.delete_node).pack(side="left")

        self.node_lb = tk.Listbox(
            side, exportselection=False, bg=INPUT_BG, fg=FG,
            selectbackground=BLUE, selectforeground="#FFFFFF",
            highlightthickness=1, highlightbackground=BORDER, relief="flat", font=("Consolas", 9),
        )
        self.node_lb.pack(fill="both", expand=True, pady=(2, 0))
        self.node_lb.bind("<<ListboxSelect>>", lambda _e: self._on_node_select())

        # Right workspace notebook
        right = ttk.Frame(paned, style="TFrame")
        paned.add(right, weight=1)

        self.nb = ttk.Notebook(right)
        self.nb.pack(fill="both", expand=True)
        self.nb.bind("<<NotebookTabChanged>>", lambda _e: self._on_tab_changed())

        self.tab_story = ttk.Frame(self.nb, style="Panel.TFrame")
        self.tab_node = ttk.Frame(self.nb, style="Panel.TFrame")
        self.tab_scene = ttk.Frame(self.nb, style="Panel.TFrame")
        self.tab_graph = ttk.Frame(self.nb, style="Panel.TFrame")
        self.tab_json = ttk.Frame(self.nb, style="Panel.TFrame")
        self.tab_catalog = ttk.Frame(self.nb, style="Panel.TFrame")

        self.nb.add(self.tab_story, text="1. Story & Cast")
        self.nb.add(self.tab_node, text="2. Node & Match")
        self.nb.add(self.tab_scene, text="3. 3D Cutscenes")
        self.nb.add(self.tab_graph, text="4. Flow Graph & Branches")
        self.nb.add(self.tab_json, text="5. Raw JSON")
        self.nb.add(self.tab_catalog, text="6. Roster & Arenas")

        self._build_tab_story()
        self._build_tab_node()
        self._build_tab_scene()
        self._build_tab_graph()
        self._build_tab_json()
        self._build_tab_catalog()

        # Bottom live validation dock
        val_bar = ttk.Frame(self, style="Panel.TFrame", padding=(12, 6))
        val_bar.pack(fill="x", padx=10, pady=(0, 8))
        val_hdr = ttk.Frame(val_bar, style="Panel.TFrame")
        val_hdr.pack(fill="x")
        self.val_summary_var = tk.StringVar(value="Open or create a custom story to begin.")
        self.val_summary_lbl = ttk.Label(val_hdr, textvariable=self.val_summary_var, style="Panel.TLabel", font=("Segoe UI", 9, "bold"))
        self.val_summary_lbl.pack(side="left")
        ttk.Button(val_hdr, text="Validate", style="Secondary.TButton", command=self.validate_current).pack(side="right")

        self.val_list = tk.Listbox(
            val_bar, height=3, bg=INPUT_BG, fg=FG, selectbackground=CARD,
            highlightthickness=1, highlightbackground=BORDER, relief="flat", font=("Consolas", 9),
        )
        self.val_list.pack(fill="x", pady=(4, 0))

    # ---- Tab 1: Story Info, Cast, Variables ------------------------------------------------------------------
    def _build_tab_story(self) -> None:
        sf = ScrollableFrame(self.tab_story)
        sf.pack(fill="both", expand=True)
        root = sf.inner
        root.columnconfigure(1, weight=1)

        meta = ttk.Frame(root, style="Panel.TFrame", padding=14)
        meta.pack(fill="x")
        meta.columnconfigure(1, weight=1)
        meta.columnconfigure(3, weight=1)

        ttk.Label(meta, text="STORY SETTINGS", style="Section.TLabel").grid(row=0, column=0, columnspan=4, sticky="w", pady=(0, 8))

        self.st_title = tk.StringVar()
        self.st_menu = tk.StringVar()
        self.st_champ = tk.StringVar(value="world")
        self.st_start = tk.StringVar()
        self.st_file_lbl = tk.StringVar(value="—")
        self.st_menu_cnt = tk.StringVar(value="0 / 24")

        ttk.Label(meta, text="Story Title:", style="Panel.TLabel").grid(row=1, column=0, sticky="w", pady=4)
        e_t = tk.Entry(meta, textvariable=self.st_title, bg=INPUT_BG, fg=FG, insertbackground=FG, relief="flat", font=("Segoe UI", 10))
        e_t.grid(row=1, column=1, sticky="ew", padx=(8, 16), pady=4, ipady=4)
        e_t.bind("<FocusOut>", lambda _e: self._apply_story_meta())

        ttk.Label(meta, text="Menu Name (max 24):", style="Panel.TLabel").grid(row=1, column=2, sticky="w", pady=4)
        mf = ttk.Frame(meta, style="Panel.TFrame")
        mf.grid(row=1, column=3, sticky="ew", padx=(8, 0), pady=4)
        e_m = tk.Entry(mf, textvariable=self.st_menu, bg=INPUT_BG, fg=FG, insertbackground=FG, relief="flat", font=("Segoe UI", 10))
        e_m.pack(side="left", fill="x", expand=True, ipady=4)
        e_m.bind("<KeyRelease>", lambda _e: self.st_menu_cnt.set(f"{len(self.st_menu.get())} / {S.STORY_MENU_MAX}"))
        e_m.bind("<FocusOut>", lambda _e: self._apply_story_meta())
        ttk.Label(mf, textvariable=self.st_menu_cnt, style="Muted.TLabel").pack(side="right", padx=(6, 0))

        ttk.Label(meta, text="Championship:", style="Panel.TLabel").grid(row=2, column=0, sticky="w", pady=4)
        cb_ch = ttk.Combobox(meta, textvariable=self.st_champ, values=sorted(S.STORY_BELTS), state="readonly")
        cb_ch.grid(row=2, column=1, sticky="ew", padx=(8, 16), pady=4)
        cb_ch.bind("<<ComboboxSelected>>", lambda _e: self._apply_story_meta())

        ttk.Label(meta, text="Start Node:", style="Panel.TLabel").grid(row=2, column=2, sticky="w", pady=4)
        self.cb_start = ttk.Combobox(meta, textvariable=self.st_start, state="readonly")
        self.cb_start.grid(row=2, column=3, sticky="ew", padx=(8, 0), pady=4)
        self.cb_start.bind("<<ComboboxSelected>>", lambda _e: self._apply_story_meta())

        ttk.Label(meta, text="File Path:", style="Muted.TLabel").grid(row=3, column=0, sticky="w", pady=(4, 0))
        ttk.Label(meta, textvariable=self.st_file_lbl, style="Muted.TLabel").grid(row=3, column=1, columnspan=3, sticky="w", padx=(8, 0), pady=(4, 0))

        # Cast roles
        cast_box = ttk.Frame(root, style="Panel.TFrame", padding=(14, 8))
        cast_box.pack(fill="x")
        ch = ttk.Frame(cast_box, style="Panel.TFrame")
        ch.pack(fill="x", pady=(0, 6))
        ttk.Label(ch, text="CAST ROLES (named roles like rival, ally, boss -> wrestler & attire)", style="Section.TLabel").pack(side="left")
        ttk.Button(ch, text="+ Add Cast Role", style="Accent.TButton", command=self._add_cast_role).pack(side="right")
        ttk.Button(ch, text="Edit Wrestler", style="Secondary.TButton", command=self._edit_cast_role).pack(side="right", padx=(0, 6))
        ttk.Button(ch, text="Remove", style="Secondary.TButton", command=self._remove_cast_role).pack(side="right", padx=(0, 6))

        self.cast_tree = ttk.Treeview(cast_box, columns=("role", "ref"), show="headings", height=6)
        self.cast_tree.heading("role", text="Role Name (use as {role})")
        self.cast_tree.heading("ref", text="Wrestler / Attire Reference")
        self.cast_tree.column("role", width=220)
        self.cast_tree.column("ref", width=520)
        self.cast_tree.pack(fill="x")
        self.cast_tree.bind("<Double-1>", lambda _e: self._edit_cast_role())

        # Story Variables
        var_box = ttk.Frame(root, style="Panel.TFrame", padding=(14, 10))
        var_box.pack(fill="x")
        vh = ttk.Frame(var_box, style="Panel.TFrame")
        vh.pack(fill="x", pady=(0, 6))
        ttk.Label(vh, text="STORY VARIABLES (integers mutated by branches, e.g. heat, trust)", style="Section.TLabel").pack(side="left")
        ttk.Button(vh, text="+ Add Variable", style="Secondary.TButton", command=self._add_var).pack(side="right")
        ttk.Button(vh, text="Remove", style="Secondary.TButton", command=self._remove_var).pack(side="right", padx=(0, 6))

        self.var_tree = ttk.Treeview(var_box, columns=("name", "val"), show="headings", height=4)
        self.var_tree.heading("name", text="Variable Name")
        self.var_tree.heading("val", text="Initial Integer Value")
        self.var_tree.column("name", width=260)
        self.var_tree.column("val", width=200)
        self.var_tree.pack(fill="x")

    # ---- Tab 2: Node & Match Editor --------------------------------------------------------------------------
    def _build_tab_node(self) -> None:
        sf = ScrollableFrame(self.tab_node)
        sf.pack(fill="both", expand=True)
        root = sf.inner

        # Node metadata
        nf = ttk.Frame(root, style="Panel.TFrame", padding=14)
        nf.pack(fill="x")
        nf.columnconfigure(1, weight=1)
        nf.columnconfigure(3, weight=1)
        ttk.Label(nf, text="NODE OVERVIEW", style="Section.TLabel").grid(row=0, column=0, columnspan=4, sticky="w", pady=(0, 8))

        self.nd_id = tk.StringVar()
        self.nd_chapter = tk.StringVar()
        self.nd_req = tk.StringVar()
        self.nd_retries = tk.StringVar(value="0")

        ttk.Label(nf, text="Node ID:", style="Panel.TLabel").grid(row=1, column=0, sticky="w", pady=4)
        idf = ttk.Frame(nf, style="Panel.TFrame")
        idf.grid(row=1, column=1, sticky="ew", padx=(8, 16), pady=4)
        tk.Entry(idf, textvariable=self.nd_id, bg=INPUT_BG, fg=FG, insertbackground=FG, relief="flat", font=("Consolas", 10)).pack(side="left", fill="x", expand=True, ipady=4)
        ttk.Button(idf, text="Rename", style="Secondary.TButton", command=self._rename_current_node).pack(side="right", padx=(6, 0))

        ttk.Label(nf, text="Chapter Heading:", style="Panel.TLabel").grid(row=1, column=2, sticky="w", pady=4)
        e_ch = tk.Entry(nf, textvariable=self.nd_chapter, bg=INPUT_BG, fg=FG, insertbackground=FG, relief="flat", font=("Segoe UI", 10))
        e_ch.grid(row=1, column=3, sticky="ew", padx=(8, 0), pady=4, ipady=4)
        e_ch.bind("<FocusOut>", lambda _e: self._apply_node_fields())

        ttk.Label(nf, text="Requirement:", style="Panel.TLabel").grid(row=2, column=0, sticky="w", pady=4)
        e_rq = tk.Entry(nf, textvariable=self.nd_req, bg=INPUT_BG, fg=FG, insertbackground=FG, relief="flat", font=("Segoe UI", 10))
        e_rq.grid(row=2, column=1, columnspan=2, sticky="ew", padx=(8, 16), pady=4, ipady=4)
        e_rq.bind("<FocusOut>", lambda _e: self._apply_node_fields())

        rf = ttk.Frame(nf, style="Panel.TFrame")
        rf.grid(row=2, column=3, sticky="ew", padx=(8, 0), pady=4)
        ttk.Label(rf, text="Retries (0-15):", style="Panel.TLabel").pack(side="left")
        e_rt = tk.Entry(rf, textvariable=self.nd_retries, bg=INPUT_BG, fg=FG, insertbackground=FG, relief="flat", width=6, font=("Consolas", 10))
        e_rt.pack(side="left", padx=(6, 0), ipady=3)
        e_rt.bind("<FocusOut>", lambda _e: self._apply_node_fields())

        # Show Opening Pyro
        sof = ttk.Frame(root, style="Panel.TFrame", padding=(14, 6))
        sof.pack(fill="x")
        self.so_en = tk.BooleanVar(value=False)
        self.so_when = tk.StringVar(value="scene")
        self.so_name = tk.StringVar(value="RAW IS WAR")
        self.so_sub = tk.StringVar(value="")
        self.so_theme = tk.StringVar(value="raw")
        self.so_ppv = tk.BooleanVar(value=False)

        so_top = ttk.Frame(sof, style="Panel.TFrame")
        so_top.pack(fill="x")
        ttk.Checkbutton(so_top, text="Play Broadcast Show Opening (Pyro & Camera Dive)", variable=self.so_en, command=self._apply_node_fields).pack(side="left")
        ttk.Checkbutton(so_top, text="PPV Style", variable=self.so_ppv, command=self._apply_node_fields).pack(side="right")

        so_row = ttk.Frame(sof, style="Panel.TFrame")
        so_row.pack(fill="x", pady=(4, 0))
        ttk.Label(so_row, text="When:", style="Muted.TLabel").pack(side="left")
        cb_w = ttk.Combobox(so_row, textvariable=self.so_when, values=["scene", "match"], state="readonly", width=9)
        cb_w.pack(side="left", padx=(4, 10))
        cb_w.bind("<<ComboboxSelected>>", lambda _e: self._apply_node_fields())

        ttk.Label(so_row, text="Theme:", style="Muted.TLabel").pack(side="left")
        cb_th = ttk.Combobox(so_row, textvariable=self.so_theme, values=S.STORY_SHOW_THEMES, state="readonly", width=9)
        cb_th.pack(side="left", padx=(4, 10))
        cb_th.bind("<<ComboboxSelected>>", lambda _e: self._apply_node_fields())

        ttk.Label(so_row, text="Show Name:", style="Muted.TLabel").pack(side="left")
        e_sn = tk.Entry(so_row, textvariable=self.so_name, bg=INPUT_BG, fg=FG, insertbackground=FG, relief="flat", width=22)
        e_sn.pack(side="left", padx=(4, 10), ipady=3)
        e_sn.bind("<FocusOut>", lambda _e: self._apply_node_fields())

        ttk.Label(so_row, text="Subtitle:", style="Muted.TLabel").pack(side="left")
        e_sb = tk.Entry(so_row, textvariable=self.so_sub, bg=INPUT_BG, fg=FG, insertbackground=FG, relief="flat", width=22)
        e_sb.pack(side="left", padx=(4, 0), ipady=3)
        e_sb.bind("<FocusOut>", lambda _e: self._apply_node_fields())

        # Match settings
        mf = ttk.Frame(root, style="Panel.TFrame", padding=(14, 10))
        mf.pack(fill="x")
        mf.columnconfigure(1, weight=1)
        mf.columnconfigure(3, weight=1)
        ttk.Label(mf, text="MATCH CONFIGURATION", style="Section.TLabel").grid(row=0, column=0, columnspan=4, sticky="w", pady=(0, 8))

        self.m_type = tk.StringVar(value="single")
        self.m_rules = tk.StringVar(value="normal")
        self.m_arena = tk.StringVar(value="raw is war")
        self.m_loc = tk.StringVar(value="ring")
        self.m_title = tk.BooleanVar(value=False)
        self.m_time = tk.StringVar(value="")

        ttk.Label(mf, text="Match Type:", style="Panel.TLabel").grid(row=1, column=0, sticky="w", pady=4)
        self.cb_mtype = ttk.Combobox(mf, textvariable=self.m_type, values=S.STORY_MATCH_TYPES_AUTHOR, state="readonly")
        self.cb_mtype.grid(row=1, column=1, sticky="ew", padx=(8, 16), pady=4)
        self.cb_mtype.bind("<<ComboboxSelected>>", lambda _e: self._on_match_type_change())

        ttk.Label(mf, text="Rules:", style="Panel.TLabel").grid(row=1, column=2, sticky="w", pady=4)
        self.cb_mrules = ttk.Combobox(mf, textvariable=self.m_rules, values=S.STORY_MATCH_RULES["single"], state="readonly")
        self.cb_mrules.grid(row=1, column=3, sticky="ew", padx=(8, 0), pady=4)
        self.cb_mrules.bind("<<ComboboxSelected>>", lambda _e: self._apply_node_fields())

        ttk.Label(mf, text="Arena:", style="Panel.TLabel").grid(row=2, column=0, sticky="w", pady=4)
        af = ttk.Frame(mf, style="Panel.TFrame")
        af.grid(row=2, column=1, sticky="ew", padx=(8, 16), pady=4)
        e_ar = tk.Entry(af, textvariable=self.m_arena, bg=INPUT_BG, fg=FG, insertbackground=FG, relief="flat", font=("Consolas", 10))
        e_ar.pack(side="left", fill="x", expand=True, ipady=4)
        e_ar.bind("<FocusOut>", lambda _e: self._apply_node_fields())
        ttk.Button(af, text="Pick Arena...", style="Secondary.TButton", command=self._pick_arena).pack(side="right", padx=(6, 0))

        ttk.Label(mf, text="Location:", style="Panel.TLabel").grid(row=2, column=2, sticky="w", pady=4)
        cb_loc = ttk.Combobox(mf, textvariable=self.m_loc, values=S.STORY_LOCATIONS, state="readonly")
        cb_loc.grid(row=2, column=3, sticky="ew", padx=(8, 0), pady=4)
        cb_loc.bind("<<ComboboxSelected>>", lambda _e: self._apply_node_fields())

        opt_f = ttk.Frame(mf, style="Panel.TFrame")
        opt_f.grid(row=3, column=0, columnspan=4, sticky="ew", pady=(6, 0))
        ttk.Checkbutton(opt_f, text="Championship Title Match", variable=self.m_title, command=self._apply_node_fields).pack(side="left")
        ttk.Label(opt_f, text="Time Limit (mins, blank=default):", style="Muted.TLabel").pack(side="left", padx=(18, 6))
        e_tm = tk.Entry(opt_f, textvariable=self.m_time, bg=INPUT_BG, fg=FG, insertbackground=FG, relief="flat", width=8)
        e_tm.pack(side="left", ipady=3)
        e_tm.bind("<FocusOut>", lambda _e: self._apply_node_fields())
        self.m_hint_var = tk.StringVar(value="")
        ttk.Label(opt_f, textvariable=self.m_hint_var, style="Muted.TLabel").pack(side="right")

        # Rumble-specific frame
        self.rumble_frame = ttk.Frame(root, style="Panel.TFrame", padding=(14, 6))
        ttk.Label(self.rumble_frame, text="ROYAL RUMBLE / BATTLE ROYAL OPTIONS", style="Section.TLabel").pack(anchor="w", pady=(0, 4))
        rrow = ttk.Frame(self.rumble_frame, style="Panel.TFrame")
        rrow.pack(fill="x")
        self.rb_entrants = tk.StringVar(value="30")
        self.rb_inring = tk.StringVar(value="4")
        self.rb_interval = tk.StringVar(value="60")
        self.rb_order = tk.StringVar(value="random")
        self.rb_pentry = tk.StringVar(value="")
        for lbl, var, w in (
            ("Entrants (4-30):", self.rb_entrants, 6),
            ("In-Ring Max:", self.rb_inring, 6),
            ("Interval (s):", self.rb_interval, 6),
            ("Player Entry # (optional):", self.rb_pentry, 6),
        ):
            ttk.Label(rrow, text=lbl, style="Muted.TLabel").pack(side="left")
            ent = tk.Entry(rrow, textvariable=var, bg=INPUT_BG, fg=FG, insertbackground=FG, relief="flat", width=w)
            ent.pack(side="left", padx=(4, 12), ipady=3)
            ent.bind("<FocusOut>", lambda _e: self._apply_node_fields())
        ttk.Label(rrow, text="Order:", style="Muted.TLabel").pack(side="left")
        cb_ro = ttk.Combobox(rrow, textvariable=self.rb_order, values=["random", "fixed"], state="readonly", width=10)
        cb_ro.pack(side="left", padx=(4, 0))
        cb_ro.bind("<<ComboboxSelected>>", lambda _e: self._apply_node_fields())

        # Participants / Slots table
        sf_box = ttk.Frame(root, style="Panel.TFrame", padding=(14, 8))
        sf_box.pack(fill="x")
        sh = ttk.Frame(sf_box, style="Panel.TFrame")
        sh.pack(fill="x", pady=(0, 6))
        ttk.Label(sh, text="MATCH PARTICIPANTS (Slots / Teams)", style="Section.TLabel").pack(side="left")
        ttk.Button(sh, text="+ Add Wrestler...", style="Accent.TButton", command=self._add_slot).pack(side="right")
        ttk.Button(sh, text="Edit", style="Secondary.TButton", command=self._edit_slot).pack(side="right", padx=(0, 4))
        ttk.Button(sh, text="Up", style="Secondary.TButton", command=lambda: self._move_slot(-1)).pack(side="right", padx=(0, 4))
        ttk.Button(sh, text="Down", style="Secondary.TButton", command=lambda: self._move_slot(1)).pack(side="right", padx=(0, 4))
        ttk.Button(sh, text="Remove", style="Secondary.TButton", command=self._remove_slot).pack(side="right", padx=(0, 4))

        self.slots_tree = ttk.Treeview(sf_box, columns=("idx", "who", "attire", "control"), show="headings", height=6)
        self.slots_tree.heading("idx", text="Slot #")
        self.slots_tree.heading("who", text="Wrestler / Role")
        self.slots_tree.heading("attire", text="Attire")
        self.slots_tree.heading("control", text="Control")
        self.slots_tree.column("idx", width=70)
        self.slots_tree.column("who", width=290)
        self.slots_tree.column("attire", width=110)
        self.slots_tree.column("control", width=120)
        self.slots_tree.pack(fill="x")
        self.slots_tree.bind("<Double-1>", lambda _e: self._edit_slot())

        # Run-ins
        ri_box = ttk.Frame(root, style="Panel.TFrame", padding=(14, 8))
        ri_box.pack(fill="x")
        rh = ttk.Frame(ri_box, style="Panel.TFrame")
        rh.pack(fill="x", pady=(0, 6))
        ttk.Label(rh, text="RUN-INS (Single / Handicap Matches)", style="Section.TLabel").pack(side="left")
        ttk.Button(rh, text="+ Add Run-In", style="Secondary.TButton", command=self._add_runin).pack(side="right")
        ttk.Button(rh, text="Remove", style="Secondary.TButton", command=self._remove_runin).pack(side="right", padx=(0, 6))

        self.runin_tree = ttk.Treeview(ri_box, columns=("who", "at", "side"), show="headings", height=3)
        self.runin_tree.heading("who", text="Wrestler / Role")
        self.runin_tree.heading("at", text="Time")
        self.runin_tree.heading("side", text="Target / Side")
        self.runin_tree.column("who", width=260)
        self.runin_tree.column("at", width=100)
        self.runin_tree.column("side", width=180)
        self.runin_tree.pack(fill="x")

    # ---- Tab 3: 3D Cutscenes & Promos ------------------------------------------------------------------------
    def _build_tab_scene(self) -> None:
        top = ttk.Frame(self.tab_scene, style="Panel.TFrame", padding=(14, 10))
        top.pack(fill="x")
        ttk.Label(top, text="PRE-MATCH 3D CUTSCENE STEPS (scene)", style="Section.TLabel").pack(side="left")
        ttk.Button(top, text="+ Set Location", style="Accent.TButton", command=lambda: self._add_scene_step("place")).pack(side="right", padx=(4, 0))
        ttk.Button(top, text="+ Dialogue Line", style="Accent.TButton", command=lambda: self._add_scene_step("say")).pack(side="right", padx=(4, 0))
        ttk.Button(top, text="+ Titantron / Stage", style="Accent.TButton", command=lambda: self._add_scene_step("tron")).pack(side="right", padx=(4, 0))
        ttk.Button(top, text="+ Player Choice", style="Secondary.TButton", command=lambda: self._add_scene_step("ask")).pack(side="right", padx=(4, 0))

        body = ttk.PanedWindow(self.tab_scene, orient="horizontal")
        body.pack(fill="both", expand=True, padx=14, pady=(0, 12))

        left = ttk.Frame(body, style="Panel.TFrame", width=340)
        body.add(left, weight=0)
        self.scene_lb = tk.Listbox(
            left, exportselection=False, bg=INPUT_BG, fg=FG,
            selectbackground=ACCENT, selectforeground="#FFFFFF",
            highlightthickness=1, highlightbackground=BORDER, relief="flat", font=("Consolas", 9),
        )
        self.scene_lb.pack(fill="both", expand=True)
        self.scene_lb.bind("<<ListboxSelect>>", lambda _e: self._on_scene_step_select())

        sbtns = ttk.Frame(left, style="Panel.TFrame", padding=(0, 6))
        sbtns.pack(fill="x")
        ttk.Button(sbtns, text="Up", style="Secondary.TButton", command=lambda: self._move_scene_step(-1)).pack(side="left", padx=(0, 4))
        ttk.Button(sbtns, text="Down", style="Secondary.TButton", command=lambda: self._move_scene_step(1)).pack(side="left", padx=(0, 4))
        ttk.Button(sbtns, text="Delete Step", style="Secondary.TButton", command=self._del_scene_step).pack(side="right")

        right = ttk.Frame(body, style="Panel.TFrame", padding=(14, 0))
        body.add(right, weight=1)
        right.columnconfigure(1, weight=1)

        self.sc_place = tk.StringVar()
        self.sc_who = tk.StringVar()
        self.sc_do = tk.StringVar()
        self.sc_cam = tk.StringVar()
        self.sc_tron = tk.StringVar()
        self.sc_tmode = tk.StringVar()

        fields = [
            ("Place (optional):", self.sc_place, [""] + S.STORY_PLACES),
            ("Speaker / Actor (who):", self.sc_who, None),
            ("Animation (do):", self.sc_do, [""] + S.STORY_ANIMS),
            ("Camera:", self.sc_cam, ["", "wide", "close", "two", "ring", "stage"]),
            ("Titantron Actor (tron):", self.sc_tron, None),
            ("Tron Mode:", self.sc_tmode, [""] + S.STORY_TRON_MODES),
        ]
        for idx, (lbl, var, vals) in enumerate(fields):
            ttk.Label(right, text=lbl, style="Panel.TLabel").grid(row=idx, column=0, sticky="w", pady=4)
            if vals is not None:
                ttk.Combobox(right, textvariable=var, values=vals, state="readonly").grid(row=idx, column=1, sticky="ew", padx=(8, 0), pady=4)
            else:
                ef = ttk.Frame(right, style="Panel.TFrame")
                ef.grid(row=idx, column=1, sticky="ew", padx=(8, 0), pady=4)
                tk.Entry(ef, textvariable=var, bg=INPUT_BG, fg=FG, insertbackground=FG, relief="flat", font=("Consolas", 10)).pack(side="left", fill="x", expand=True, ipady=3)
                ttk.Button(ef, text="Pick...", style="Secondary.TButton", command=lambda v=var: self._pick_into_var(v)).pack(side="right", padx=(6, 0))

        ttk.Label(right, text="Dialogue / Speech (say):", style="Panel.TLabel").grid(row=6, column=0, sticky="nw", pady=4)
        self.sc_say = tk.Text(
            right, height=4, bg=INPUT_BG, fg=FG, insertbackground=FG, wrap="word",
            font=("Segoe UI", 10), relief="flat", highlightthickness=1, highlightbackground=BORDER,
        )
        self.sc_say.grid(row=6, column=1, sticky="ew", padx=(8, 0), pady=4)

        ttk.Label(right, text="Step Raw JSON (advanced fields like cast / ask / options / if):", style="Muted.TLabel").grid(row=7, column=0, columnspan=2, sticky="w", pady=(10, 2))
        self.sc_raw = tk.Text(
            right, height=8, bg=INPUT_BG, fg=FG, insertbackground=FG, wrap="none",
            font=("Consolas", 9), relief="flat", highlightthickness=1, highlightbackground=BORDER,
        )
        self.sc_raw.grid(row=8, column=0, columnspan=2, sticky="nsew", pady=(0, 6))
        right.rowconfigure(8, weight=1)

        ab = ttk.Frame(right, style="Panel.TFrame")
        ab.grid(row=9, column=0, columnspan=2, sticky="e")
        ttk.Button(ab, text="Apply Form Fields", style="Accent.TButton", command=self._apply_scene_step_form).pack(side="right")
        ttk.Button(ab, text="Apply Raw Step JSON", style="Secondary.TButton", command=self._apply_scene_step_raw).pack(side="right", padx=(0, 8))

    # ---- Tab 4: Visual Flow Graph & Branches -----------------------------------------------------------------
    def _build_tab_graph(self) -> None:
        vp = ttk.PanedWindow(self.tab_graph, orient="vertical")
        vp.pack(fill="both", expand=True, padx=12, pady=10)

        g_top = ttk.Frame(vp, style="Panel.TFrame")
        vp.add(g_top, weight=3)
        gbar = ttk.Frame(g_top, style="Panel.TFrame", padding=(4, 4))
        gbar.pack(fill="x")
        ttk.Label(gbar, text="VISUAL STORY FLOW GRAPH  (Click a node to edit; drag cards to organize)", style="Section.TLabel").pack(side="left")
        ttk.Button(gbar, text="Auto-Layout", style="Secondary.TButton", command=self._reset_graph_layout).pack(side="right")

        self.graph_canvas = tk.Canvas(g_top, bg="#0F1116", highlightthickness=1, highlightbackground=BORDER)
        self.graph_canvas.pack(fill="both", expand=True)
        self.graph_canvas.bind("<Button-1>", self._graph_on_down)
        self.graph_canvas.bind("<B1-Motion>", self._graph_on_drag)
        self.graph_canvas.bind("<ButtonRelease-1>", self._graph_on_up)

        b_bot = ttk.Frame(vp, style="Panel.TFrame", padding=(4, 8))
        vp.add(b_bot, weight=2)
        bh = ttk.Frame(b_bot, style="Panel.TFrame")
        bh.pack(fill="x", pady=(0, 6))
        self.br_title_var = tk.StringVar(value="BRANCHES FOR SELECTED NODE")
        ttk.Label(bh, textvariable=self.br_title_var, style="Section.TLabel").pack(side="left")
        ttk.Button(bh, text="+ Add Branch", style="Accent.TButton", command=self._add_branch).pack(side="right")
        ttk.Button(bh, text="Up", style="Secondary.TButton", command=lambda: self._move_branch(-1)).pack(side="right", padx=(0, 4))
        ttk.Button(bh, text="Down", style="Secondary.TButton", command=lambda: self._move_branch(1)).pack(side="right", padx=(0, 4))
        ttk.Button(bh, text="Remove", style="Secondary.TButton", command=self._del_branch).pack(side="right", padx=(0, 4))

        self.br_tree = ttk.Treeview(b_bot, columns=("idx", "cond", "next", "set", "post"), show="headings", height=5)
        self.br_tree.heading("idx", text="#")
        self.br_tree.heading("cond", text="Condition (if)")
        self.br_tree.heading("next", text="Next Target")
        self.br_tree.heading("set", text="Set Vars")
        self.br_tree.heading("post", text="Post-Match Scene")
        self.br_tree.column("idx", width=36)
        self.br_tree.column("cond", width=180)
        self.br_tree.column("next", width=160)
        self.br_tree.column("set", width=210)
        self.br_tree.column("post", width=150)
        self.br_tree.pack(fill="both", expand=True)
        self.br_tree.bind("<<TreeviewSelect>>", lambda _e: self._on_branch_select())

        edit_row = ttk.Frame(b_bot, style="Panel.TFrame", padding=(0, 6))
        edit_row.pack(fill="x")
        self.br_cond = tk.StringVar()
        self.br_next = tk.StringVar(value="end")
        self.br_set = tk.StringVar()

        ttk.Label(edit_row, text="If:", style="Panel.TLabel").pack(side="left")
        ttk.Combobox(
            edit_row, textvariable=self.br_cond, width=18,
            values=["", "win", "loss", "win by pinfall", "win by submission", "win by dq", "choice 1", "choice 2", "choice 3"],
        ).pack(side="left", padx=(4, 10))
        ttk.Label(edit_row, text="Next:", style="Panel.TLabel").pack(side="left")
        self.cb_br_next = ttk.Combobox(edit_row, textvariable=self.br_next, width=20)
        self.cb_br_next.pack(side="left", padx=(4, 10))
        ttk.Label(edit_row, text="Set (k=v, ...):", style="Panel.TLabel").pack(side="left")
        tk.Entry(edit_row, textvariable=self.br_set, bg=INPUT_BG, fg=FG, insertbackground=FG, relief="flat", width=22, font=("Consolas", 9)).pack(side="left", padx=(4, 10), ipady=3)
        ttk.Button(edit_row, text="Update Branch", style="Accent.TButton", command=self._update_branch).pack(side="right")

    # ---- Tab 5: Raw JSON -------------------------------------------------------------------------------------
    def _build_tab_json(self) -> None:
        bar = ttk.Frame(self.tab_json, style="Panel.TFrame", padding=(12, 8))
        bar.pack(fill="x")
        ttk.Label(bar, text="RAW STORY JSON", style="Section.TLabel").pack(side="left")
        ttk.Button(bar, text="Apply JSON to Story", style="Accent.TButton", command=self._apply_raw_json).pack(side="right")
        ttk.Button(bar, text="Format JSON", style="Secondary.TButton", command=self._format_raw_json).pack(side="right", padx=(0, 8))
        ttk.Button(bar, text="Reload from Forms", style="Secondary.TButton", command=self._refresh_raw_json).pack(side="right", padx=(0, 8))

        mid = ttk.Frame(self.tab_json, style="Panel.TFrame", padding=(12, 0, 12, 12))
        mid.pack(fill="both", expand=True)
        self.raw_txt = tk.Text(
            mid, bg=INPUT_BG, fg=FG, insertbackground=FG, wrap="none",
            font=("Consolas", 10), relief="flat", highlightthickness=1, highlightbackground=BORDER,
        )
        sb_y = ttk.Scrollbar(mid, orient="vertical", command=self.raw_txt.yview)
        sb_x = ttk.Scrollbar(self.tab_json, orient="horizontal", command=self.raw_txt.xview)
        self.raw_txt.configure(yscrollcommand=sb_y.set, xscrollcommand=sb_x.set)
        self.raw_txt.pack(side="left", fill="both", expand=True)
        sb_y.pack(side="right", fill="y")
        sb_x.pack(fill="x", padx=12, pady=(0, 8))

    # ---- Tab 6: Installed Roster & Arenas Browser + Diagnostics ---------------------------------------------
    def _build_tab_catalog(self) -> None:
        sub_nb = ttk.Notebook(self.tab_catalog)
        sub_nb.pack(fill="both", expand=True, padx=10, pady=10)

        # Wrestlers subtab
        wf = ttk.Frame(sub_nb, style="Panel.TFrame", padding=10)
        sub_nb.add(wf, text="Installed Wrestlers")
        wbar = ttk.Frame(wf, style="Panel.TFrame")
        wbar.pack(fill="x", pady=(0, 6))
        ttk.Label(wbar, text="Search:", style="Panel.TLabel").pack(side="left")
        self.cat_wq = tk.StringVar()
        self.cat_wq.trace_add("write", lambda *_: self._refresh_catalog_wrestlers())
        tk.Entry(wbar, textvariable=self.cat_wq, bg=INPUT_BG, fg=FG, insertbackground=FG, relief="flat", width=28).pack(side="left", padx=(6, 12), ipady=3)
        ttk.Label(wbar, text="Pack:", style="Panel.TLabel").pack(side="left")
        self.cat_wsrc = tk.StringVar(value="All Games / Packs")
        self.cb_cat_wsrc = ttk.Combobox(wbar, textvariable=self.cat_wsrc, state="readonly", width=26)
        self.cb_cat_wsrc.pack(side="left", padx=(6, 12))
        self.cb_cat_wsrc.bind("<<ComboboxSelected>>", lambda _e: self._refresh_catalog_wrestlers())
        ttk.Button(wbar, text="Copy Selected ID", style="Secondary.TButton", command=self._copy_cat_wrestler).pack(side="right")

        self.cat_wtree = ttk.Treeview(wf, columns=("name", "sid", "num", "src", "attires"), show="headings")
        for c, h, w in (("name", "Name", 180), ("sid", "Story ID", 170), ("num", "Hex ID", 80), ("src", "Game / Pack", 180), ("attires", "Attires 1-4", 300)):
            self.cat_wtree.heading(c, text=h)
            self.cat_wtree.column(c, width=w)
        wsb = ttk.Scrollbar(wf, orient="vertical", command=self.cat_wtree.yview)
        self.cat_wtree.configure(yscrollcommand=wsb.set)
        self.cat_wtree.pack(side="left", fill="both", expand=True)
        wsb.pack(side="right", fill="y")

        # Arenas subtab
        af = ttk.Frame(sub_nb, style="Panel.TFrame", padding=10)
        sub_nb.add(af, text="Installed Arenas")
        abar = ttk.Frame(af, style="Panel.TFrame")
        abar.pack(fill="x", pady=(0, 6))
        ttk.Label(abar, text="Search:", style="Panel.TLabel").pack(side="left")
        self.cat_aq = tk.StringVar()
        self.cat_aq.trace_add("write", lambda *_: self._refresh_catalog_arenas())
        tk.Entry(abar, textvariable=self.cat_aq, bg=INPUT_BG, fg=FG, insertbackground=FG, relief="flat", width=28).pack(side="left", padx=(6, 12), ipady=3)
        ttk.Button(abar, text="Copy Arena Key", style="Secondary.TButton", command=self._copy_cat_arena).pack(side="right")

        self.cat_atree = ttk.Treeview(af, columns=("name", "key", "group", "tron"), show="headings")
        for c, h, w in (("name", "Arena Name", 240), ("key", "Story Key", 230), ("group", "Pack / Game", 190), ("tron", "Cutscene Mode", 130)):
            self.cat_atree.heading(c, text=h)
            self.cat_atree.column(c, width=w)
        asb = ttk.Scrollbar(af, orient="vertical", command=self.cat_atree.yview)
        self.cat_atree.configure(yscrollcommand=asb.set)
        self.cat_atree.pack(side="left", fill="both", expand=True)
        asb.pack(side="right", fill="y")

        # Diagnostics subtab
        df = ttk.Frame(sub_nb, style="Panel.TFrame", padding=10)
        sub_nb.add(df, text="Install Diagnostics")
        dbar = ttk.Frame(df, style="Panel.TFrame")
        dbar.pack(fill="x", pady=(0, 6))
        self.diag_lbl = ttk.Label(dbar, text="Scan all installed wrestlers, arenas, and stories for errors/warnings.", style="Panel.TLabel")
        self.diag_lbl.pack(side="left")
        ttk.Button(dbar, text="Run Full Diagnostics", style="Accent.TButton", command=self._run_diagnostics_async).pack(side="right")
        self.diag_txt = tk.Text(
            df, bg=INPUT_BG, fg=FG, relief="flat", font=("Consolas", 9),
            highlightthickness=1, highlightbackground=BORDER, state="disabled",
        )
        dsb = ttk.Scrollbar(df, orient="vertical", command=self.diag_txt.yview)
        self.diag_txt.configure(yscrollcommand=dsb.set)
        self.diag_txt.pack(side="left", fill="both", expand=True)
        dsb.pack(side="right", fill="y")

    # ---- Background catalog & diagnostics queue (100% thread-safe) -------------------------------------------
    def _poll_bg_queue(self) -> None:
        try:
            while True:
                kind, payload = self._bg_queue.get_nowait()
                if kind == "catalog_ok":
                    self._on_catalog_loaded(payload)
                elif kind == "catalog_err":
                    self.hdr_sub_var.set(f"Game Folder: {self.game_dir}  |  Catalog scan error: {payload}")
                elif kind == "diag_ok":
                    self._show_diagnostics(payload)
        except queue.Empty:
            pass
        if self.winfo_exists():
            self.after(120, self._poll_bg_queue)

    def _load_catalog_async(self) -> None:
        def _worker():
            try:
                cat = self.studio.story_catalog()
            except Exception as exc:
                self._bg_queue.put(("catalog_err", str(exc)))
                return
            self._bg_queue.put(("catalog_ok", cat))

        threading.Thread(target=_worker, daemon=True).start()

    def _on_catalog_loaded(self, cat: Dict[str, Any]) -> None:
        self.catalog = cat
        w_n = len(cat.get("wrestlers") or [])
        a_n = len(cat.get("arenas") or [])
        self.hdr_sub_var.set(f"Game Folder: {self.game_dir}  |  {w_n} Wrestlers, {a_n} Arenas loaded")
        self.cb_cat_wsrc.configure(values=["All Games / Packs"] + list(cat.get("sources") or []))
        self._refresh_catalog_wrestlers()
        self._refresh_catalog_arenas()

    def _refresh_catalog_wrestlers(self) -> None:
        q = self.cat_wq.get().strip().lower()
        src = self.cat_wsrc.get()
        self.cat_wtree.delete(*self.cat_wtree.get_children())
        count = 0
        for w in self.catalog.get("wrestlers") or []:
            if src != "All Games / Packs" and w.get("source_game") != src:
                continue
            if q and q not in f"{w.get('name', '')} {w.get('sid', '')} {w.get('source_game', '')}".lower():
                continue
            albl = ", ".join(f"{a['attire']}:{a['label']}" for a in (w.get("attires") or [])[:4])
            self.cat_wtree.insert("", "end", values=(w.get("name", ""), w.get("sid", ""), w.get("game_number", ""), w.get("source_game", ""), albl))
            count += 1
            if count >= 600:
                break

    def _refresh_catalog_arenas(self) -> None:
        q = self.cat_aq.get().strip().lower()
        self.cat_atree.delete(*self.cat_atree.get_children())
        for a in self.catalog.get("arenas") or []:
            if q and q not in f"{a.get('name', '')} {a.get('key', '')} {a.get('group', '')}".lower():
                continue
            tron = "Titantron" if a.get("has_titantron") else "Stage Callout"
            self.cat_atree.insert("", "end", values=(a.get("name", ""), a.get("key", ""), a.get("group", ""), tron))

    def _copy_cat_wrestler(self) -> None:
        sel = self.cat_wtree.selection()
        if not sel:
            return
        sid = self.cat_wtree.item(sel[0], "values")[1]
        self.clipboard_clear()
        self.clipboard_append(sid)

    def _copy_cat_arena(self) -> None:
        sel = self.cat_atree.selection()
        if not sel:
            return
        key = self.cat_atree.item(sel[0], "values")[1]
        self.clipboard_clear()
        self.clipboard_append(key)

    def _run_diagnostics_async(self) -> None:
        self.diag_lbl.configure(text="Running full diagnostics...")

        def _worker():
            d = self.studio.diagnostics()
            self._bg_queue.put(("diag_ok", d))

        threading.Thread(target=_worker, daemon=True).start()

    def _show_diagnostics(self, d: Dict[str, Any]) -> None:
        c = d.get("counts") or {}
        self.diag_lbl.configure(
            text=f"{c.get('wrestlers', 0)} wrestlers, {c.get('arenas', 0)} arenas, {c.get('stories', 0)} stories — "
                 f"{c.get('error', 0)} errors, {c.get('warning', 0)} warnings"
        )
        lines = []
        for it in d.get("issues") or []:
            sev = (it.get("severity") or "info").upper()
            if sev == "INFO":
                continue
            lines.append(f"[{sev:<7}] {it.get('where', '')}: {it.get('message', '')}")
        if not lines:
            lines.append("Zero errors or warnings!")
        self.diag_txt.configure(state="normal")
        self.diag_txt.delete("1.0", "end")
        self.diag_txt.insert("1.0", "\n".join(lines))
        self.diag_txt.configure(state="disabled")

    # ---- Story list & file operations ------------------------------------------------------------------------
    def refresh_all(self) -> None:
        self.refresh_stories()
        self._load_catalog_async()

    def refresh_stories(self, select_path: Optional[str] = None) -> None:
        info = self.studio.stories()
        self.stories_meta = info.get("stories") or []
        self.story_lb.delete(0, "end")
        target = select_path or self.current_path
        sel_idx = None
        for idx, s in enumerate(self.stories_meta):
            errs = sum(1 for i in (s.get("issues") or []) if i.get("severity") == "error")
            warns = sum(1 for i in (s.get("issues") or []) if i.get("severity") == "warning")
            tag = "[ERR]" if errs else ("[WARN]" if warns else "[OK]")
            label = f"{tag} {s.get('title') or s.get('file') or s.get('path')}"
            self.story_lb.insert("end", label)
            if target and s.get("path") == target:
                sel_idx = idx
        if sel_idx is None and self.stories_meta:
            sel_idx = 0
        if sel_idx is not None:
            self.story_lb.selection_set(sel_idx)
            self.open_story(self.stories_meta[sel_idx]["path"])

    def _on_story_select(self) -> None:
        sel = self.story_lb.curselection()
        if not sel:
            return
        path = self.stories_meta[sel[0]]["path"]
        if path == self.current_path:
            return
        if self.dirty and not messagebox.askyesno("Unsaved Changes", "Discard unsaved changes to the current story?"):
            return
        self.open_story(path)

    def open_story(self, rel_path: str) -> None:
        try:
            doc = self.studio.story(rel_path)
        except Exception as exc:
            messagebox.showerror("Open Story Error", str(exc))
            return
        self.current_path = doc["path"]
        data = doc["story"].get("data")
        if not isinstance(data, dict):
            messagebox.showerror("Invalid JSON", f"{rel_path} has a JSON syntax error:\n{doc['story'].get('error')}")
            return
        self.current_data = copy.deepcopy(data)
        self.current_data.setdefault("nodes", {})
        self.dirty = False
        self._graph_pos.clear()

        nodes = self.current_data["nodes"]
        start = self.current_data.get("start")
        self.current_node_id = start if start in nodes else (next(iter(nodes), None))

        self._populate_story_ui()
        self._populate_nodes_list()
        self._populate_node_ui()
        self._refresh_raw_json()
        self._draw_graph()
        self.validate_current()
        self._update_title_bar()

    def _mark_dirty(self) -> None:
        if self._suppress_sync:
            return
        self.dirty = True
        self._update_title_bar()

    def _update_title_bar(self) -> None:
        star = " *" if self.dirty else ""
        nm = self.current_path or "No Story Open"
        self.title(f"Ultimate No Mercy — Custom Story Creator [{nm}{star}]")

    def create_new_story(self) -> None:
        dlg = NewStoryDialog(self)
        self.wait_window(dlg)
        if not dlg.result:
            return
        try:
            res = self.studio.new_story(dlg.result)
        except SRV.ApiError as exc:
            messagebox.showerror("New Story", exc.message)
            return
        self.refresh_stories(select_path=res["path"])

    def save_story(self) -> None:
        if not self.current_path or self.current_data is None:
            return
        self._apply_story_meta(silent=True)
        self._apply_node_fields(silent=True)
        abs_path = self.studio.resolve(self.current_path)
        out = SRV.render_json(
            self.current_data,
            {"kind": "dump", "indent": 2, "newline": "\n", "final": True, "bom": False, "ensure_ascii": False},
        )
        try:
            self.studio.write_bytes(abs_path, out)
        except Exception as exc:
            messagebox.showerror("Save Error", str(exc))
            return
        self.dirty = False
        self._update_title_bar()
        self.validate_current()
        # Update sidebar badge without reloading away edits
        info = self.studio.stories()
        self.stories_meta = info.get("stories") or []
        self.story_lb.delete(0, "end")
        for idx, s in enumerate(self.stories_meta):
            errs = sum(1 for i in (s.get("issues") or []) if i.get("severity") == "error")
            warns = sum(1 for i in (s.get("issues") or []) if i.get("severity") == "warning")
            tag = "[ERR]" if errs else ("[WARN]" if warns else "[OK]")
            self.story_lb.insert("end", f"{tag} {s.get('title') or s.get('file')}")
            if s.get("path") == self.current_path:
                self.story_lb.selection_set(idx)
        self.val_summary_var.set(self.val_summary_var.get() + f"  — Saved {self.current_path}!")

    def delete_current_story(self) -> None:
        if not self.current_path:
            return
        if not messagebox.askyesno("Delete Story", f"Move {self.current_path} to backup and remove it from stories/?"):
            return
        try:
            self.studio.delete_story({"path": self.current_path})
        except Exception as exc:
            messagebox.showerror("Delete Error", str(exc))
            return
        self.current_path = None
        self.current_data = None
        self.current_node_id = None
        self.dirty = False
        self.refresh_stories()

    def open_import_dialog(self) -> None:
        dlg = ImportStoryDialog(self, self.studio)
        self.wait_window(dlg)
        if dlg.saved_path:
            self.refresh_stories(select_path=dlg.saved_path)

    def open_ai_prompt_dialog(self) -> None:
        AIPromptDialog(self, self.studio, self.catalog)

    # ---- Story Info / Cast / Vars UI Sync --------------------------------------------------------------------
    def _populate_story_ui(self) -> None:
        if self.current_data is None:
            return
        self._suppress_sync = True
        try:
            self.st_title.set(self.current_data.get("title") or "")
            menu = self.current_data.get("menu") or ""
            self.st_menu.set(menu)
            self.st_menu_cnt.set(f"{len(menu)} / {S.STORY_MENU_MAX}")
            self.st_champ.set(self.current_data.get("championship") or "world")
            nids = list((self.current_data.get("nodes") or {}).keys())
            self.cb_start.configure(values=nids)
            self.st_start.set(self.current_data.get("start") or (nids[0] if nids else ""))
            self.st_file_lbl.set(self.current_path or "—")

            self.cast_tree.delete(*self.cast_tree.get_children())
            for role, ref in (self.current_data.get("cast") or {}).items():
                self.cast_tree.insert("", "end", iid=role, values=(role, json.dumps(ref) if not isinstance(ref, str) else ref))

            self.var_tree.delete(*self.var_tree.get_children())
            for k, v in (self.current_data.get("vars") or {}).items():
                self.var_tree.insert("", "end", iid=k, values=(k, str(v)))
        finally:
            self._suppress_sync = False

    def _apply_story_meta(self, silent: bool = False) -> None:
        if self._suppress_sync or self.current_data is None:
            return
        self.current_data["title"] = self.st_title.get().strip() or "Untitled Story"
        self.current_data["menu"] = self.st_menu.get().strip()[:S.STORY_MENU_MAX] or self.current_data["title"][:S.STORY_MENU_MAX]
        self.current_data["championship"] = self.st_champ.get().strip() or "world"
        st = self.st_start.get().strip()
        if st and st in (self.current_data.get("nodes") or {}):
            self.current_data["start"] = st
        if not silent:
            self._mark_dirty()
            self._populate_nodes_list()
            self._draw_graph()
            self.validate_current()

    def _add_cast_role(self) -> None:
        if self.current_data is None:
            return
        role = self._prompt_text("New Cast Role", "Role name (e.g. rival, boss, ally):")
        if not role:
            return
        role = re.sub(r"[^a-zA-Z0-9_]+", "_", role.strip().lower()).strip("_")
        if not role:
            return
        dlg = WrestlerPickerDialog(self, self.catalog, list((self.current_data.get("cast") or {}).keys()), allow_roles=False, title=f"Pick Wrestler for '{role}'")
        self.wait_window(dlg)
        if not dlg.result:
            return
        ref = f"{dlg.result['who']}#{dlg.result['attire']}" if dlg.result["attire"] else dlg.result["who"]
        self.current_data.setdefault("cast", {})[role] = ref
        self._mark_dirty()
        self._populate_story_ui()
        self.validate_current()

    def _edit_cast_role(self) -> None:
        if self.current_data is None:
            return
        sel = self.cast_tree.selection()
        if not sel:
            return
        role = sel[0]
        cur = (self.current_data.get("cast") or {}).get(role, "")
        who = cur.split("#")[0] if isinstance(cur, str) else ""
        dlg = WrestlerPickerDialog(self, self.catalog, list((self.current_data.get("cast") or {}).keys()), allow_roles=False, initial_who=who, title=f"Edit Role '{role}'")
        self.wait_window(dlg)
        if not dlg.result:
            return
        ref = f"{dlg.result['who']}#{dlg.result['attire']}" if dlg.result["attire"] else dlg.result["who"]
        self.current_data.setdefault("cast", {})[role] = ref
        self._mark_dirty()
        self._populate_story_ui()
        self.validate_current()

    def _remove_cast_role(self) -> None:
        if self.current_data is None:
            return
        sel = self.cast_tree.selection()
        if not sel:
            return
        self.current_data.get("cast", {}).pop(sel[0], None)
        self._mark_dirty()
        self._populate_story_ui()
        self.validate_current()

    def _add_var(self) -> None:
        if self.current_data is None:
            return
        name = self._prompt_text("New Story Variable", "Variable name (e.g. heat, ally_trust):")
        if not name:
            return
        name = re.sub(r"[^a-zA-Z0-9_]+", "_", name.strip().lower()).strip("_")
        if not name:
            return
        val_s = self._prompt_text("Initial Value", f"Initial integer value for '{name}':", default="0")
        try:
            iv = int(val_s or "0")
        except ValueError:
            iv = 0
        self.current_data.setdefault("vars", {})[name] = iv
        self._mark_dirty()
        self._populate_story_ui()

    def _remove_var(self) -> None:
        if self.current_data is None:
            return
        sel = self.var_tree.selection()
        if not sel:
            return
        self.current_data.get("vars", {}).pop(sel[0], None)
        self._mark_dirty()
        self._populate_story_ui()

    # ---- Nodes Sidebar Operations ----------------------------------------------------------------------------
    def _populate_nodes_list(self) -> None:
        self.node_lb.delete(0, "end")
        if self.current_data is None:
            return
        nodes = self.current_data.get("nodes") or {}
        start = self.current_data.get("start") or next(iter(nodes), None)
        nids = list(nodes.keys())
        self.cb_start.configure(values=nids)
        self.cb_br_next.configure(values=nids + ["end", "gameover"])
        for idx, nid in enumerate(nids):
            nd = nodes[nid] if isinstance(nodes[nid], dict) else {}
            mtype = ((nd.get("match") or {}).get("type") or "match") if isinstance(nd.get("match"), dict) else "scene"
            prefix = "★ " if nid == start else "  "
            self.node_lb.insert("end", f"{prefix}{nid}  [{mtype}]")
            if nid == self.current_node_id:
                self.node_lb.selection_set(idx)

    def _on_node_select(self) -> None:
        if self.current_data is None:
            return
        sel = self.node_lb.curselection()
        if not sel:
            return
        nids = list((self.current_data.get("nodes") or {}).keys())
        if sel[0] >= len(nids):
            return
        self._apply_node_fields(silent=True)
        self.current_node_id = nids[sel[0]]
        self._populate_node_ui()
        self._draw_graph()

    def _current_node(self) -> Optional[Dict[str, Any]]:
        if self.current_data is None or not self.current_node_id:
            return None
        nd = (self.current_data.get("nodes") or {}).get(self.current_node_id)
        return nd if isinstance(nd, dict) else None

    def add_node(self) -> None:
        if self.current_data is None:
            return
        nodes = self.current_data.setdefault("nodes", {})
        i = len(nodes) + 1
        while f"match_{i}" in nodes:
            i += 1
        nid = f"match_{i}"
        nodes[nid] = {
            "chapter": f"CHAPTER {i}",
            "requirement": "Win the match to advance!",
            "match": {"type": "single", "arena": "raw is war", "rules": "normal", "slots": ["player", "the_rock"]},
            "branches": [{"if": "win", "next": "end"}, {"next": "gameover"}],
        }
        self.current_node_id = nid
        self._mark_dirty()
        self._populate_nodes_list()
        self._populate_node_ui()
        self._draw_graph()
        self.validate_current()

    def duplicate_node(self) -> None:
        nd = self._current_node()
        if nd is None or self.current_data is None:
            return
        nodes = self.current_data["nodes"]
        i = 2
        base = self.current_node_id or "node"
        while f"{base}_{i}" in nodes:
            i += 1
        nid = f"{base}_{i}"
        nodes[nid] = copy.deepcopy(nd)
        self.current_node_id = nid
        self._mark_dirty()
        self._populate_nodes_list()
        self._populate_node_ui()
        self._draw_graph()
        self.validate_current()

    def delete_node(self) -> None:
        if self.current_data is None or not self.current_node_id:
            return
        nodes = self.current_data.get("nodes") or {}
        if len(nodes) <= 1:
            messagebox.showwarning("Delete Node", "A story must have at least one node.")
            return
        if not messagebox.askyesno("Delete Node", f"Delete node '{self.current_node_id}'?"):
            return
        del nodes[self.current_node_id]
        self._graph_pos.pop(self.current_node_id, None)
        if self.current_data.get("start") == self.current_node_id:
            self.current_data["start"] = next(iter(nodes))
        self.current_node_id = next(iter(nodes))
        self._mark_dirty()
        self._populate_story_ui()
        self._populate_nodes_list()
        self._populate_node_ui()
        self._draw_graph()
        self.validate_current()

    def set_start_node(self) -> None:
        if self.current_data is None or not self.current_node_id:
            return
        self.current_data["start"] = self.current_node_id
        self.st_start.set(self.current_node_id)
        self._mark_dirty()
        self._populate_nodes_list()
        self._draw_graph()

    def _rename_current_node(self) -> None:
        if self.current_data is None or not self.current_node_id:
            return
        new_id = re.sub(r"[^a-zA-Z0-9_]+", "_", self.nd_id.get().strip().lower()).strip("_")
        old_id = self.current_node_id
        if not new_id or new_id == old_id:
            return
        nodes = self.current_data["nodes"]
        if new_id in nodes or new_id in ("end", "gameover"):
            messagebox.showwarning("Rename Node", f"Node ID '{new_id}' is already used or reserved.")
            self.nd_id.set(old_id)
            return
        rebuilt = {}
        for k, v in nodes.items():
            rebuilt[new_id if k == old_id else k] = v
        self.current_data["nodes"] = rebuilt
        if self.current_data.get("start") == old_id:
            self.current_data["start"] = new_id
        for nd in rebuilt.values():
            if isinstance(nd, dict):
                for br in nd.get("branches") or []:
                    if isinstance(br, dict) and br.get("next") == old_id:
                        br["next"] = new_id
        if old_id in self._graph_pos:
            self._graph_pos[new_id] = self._graph_pos.pop(old_id)
        self.current_node_id = new_id
        self._mark_dirty()
        self._populate_story_ui()
        self._populate_nodes_list()
        self._populate_node_ui()
        self._draw_graph()
        self.validate_current()

    # ---- Node & Match Editor Sync ----------------------------------------------------------------------------
    def _populate_node_ui(self) -> None:
        nd = self._current_node()
        if nd is None:
            return
        self._suppress_sync = True
        try:
            self.nd_id.set(self.current_node_id or "")
            self.nd_chapter.set(nd.get("chapter") or "")
            self.nd_req.set(nd.get("requirement") or "")
            self.nd_retries.set(str(nd.get("retries", 0)))

            so = nd.get("show_opening")
            if isinstance(so, dict):
                self.so_en.set(True)
                self.so_when.set(so.get("when") or "scene")
                self.so_name.set(so.get("show_name") or "RAW IS WAR")
                self.so_sub.set(so.get("subtitle") or "")
                self.so_theme.set(so.get("theme") or "raw")
                self.so_ppv.set(bool(so.get("ppv", False)))
            elif so is True:
                self.so_en.set(True)
                self.so_when.set("scene")
                self.so_name.set("RAW IS WAR")
                self.so_sub.set("")
                self.so_theme.set("raw")
                self.so_ppv.set(False)
            else:
                self.so_en.set(False)

            m = nd.get("match") if isinstance(nd.get("match"), dict) else {}
            mtype = m.get("type") or "single"
            self.m_type.set(mtype)
            rules_opts = S.STORY_MATCH_RULES.get(mtype, ["normal"])
            self.cb_mrules.configure(values=rules_opts)
            self.m_rules.set(m.get("rules") or rules_opts[0])
            self.m_arena.set(m.get("arena") or "raw is war")
            self.m_loc.set(m.get("location") or "ring")
            self.m_title.set(bool(m.get("title", False)))
            self.m_time.set("" if m.get("time_limit") is None else str(m.get("time_limit")))

            meta = S.STORY_MATCH_META.get(mtype, {})
            self.m_hint_var.set(meta.get("label", ""))
            if meta.get("rumble"):
                self.rumble_frame.pack(fill="x", before=self.slots_tree.master)
                self.rb_entrants.set(str(m.get("entrants", 30)))
                self.rb_inring.set(str(m.get("in_ring", 4)))
                self.rb_interval.set(str(m.get("interval", 60)))
                self.rb_order.set(m.get("rumble_order") or "random")
                self.rb_pentry.set("" if m.get("player_entry") is None else str(m.get("player_entry")))
            else:
                self.rumble_frame.pack_forget()

            self._refresh_slots_tree()
            self._refresh_runins_tree()
            self._refresh_scene_list()
            self._refresh_branches_tree()
        finally:
            self._suppress_sync = False

    def _on_match_type_change(self) -> None:
        mtype = self.m_type.get()
        rules_opts = S.STORY_MATCH_RULES.get(mtype, ["normal"])
        self.cb_mrules.configure(values=rules_opts)
        if self.m_rules.get() not in rules_opts:
            self.m_rules.set(rules_opts[0])
        self._apply_node_fields()
        self._populate_node_ui()

    def _apply_node_fields(self, silent: bool = False) -> None:
        nd = self._current_node()
        if self._suppress_sync or nd is None:
            return
        ch = self.nd_chapter.get().strip()
        if ch:
            nd["chapter"] = ch
        else:
            nd.pop("chapter", None)
        rq = self.nd_req.get().strip()
        if rq:
            nd["requirement"] = rq
        else:
            nd.pop("requirement", None)
        try:
            rt = max(0, min(15, int(self.nd_retries.get().strip() or "0")))
        except ValueError:
            rt = 0
        if rt:
            nd["retries"] = rt
        else:
            nd.pop("retries", None)

        if self.so_en.get():
            so_obj: Dict[str, Any] = {
                "when": self.so_when.get() or "scene",
                "show_name": self.so_name.get().strip() or "RAW IS WAR",
                "theme": self.so_theme.get() or "raw",
            }
            if self.so_sub.get().strip():
                so_obj["subtitle"] = self.so_sub.get().strip()
            if self.so_ppv.get():
                so_obj["ppv"] = True
            nd["show_opening"] = so_obj
        else:
            nd.pop("show_opening", None)

        m = nd.setdefault("match", {})
        m["type"] = self.m_type.get() or "single"
        m["rules"] = self.m_rules.get() or "normal"
        m["arena"] = self.m_arena.get().strip() or "raw is war"
        loc = self.m_loc.get() or "ring"
        if loc != "ring":
            m["location"] = loc
        else:
            m.pop("location", None)
        if self.m_title.get():
            m["title"] = True
        else:
            m.pop("title", None)
        ts = self.m_time.get().strip()
        if ts.isdigit() and int(ts) > 0:
            m["time_limit"] = int(ts)
        else:
            m.pop("time_limit", None)

        if S.STORY_MATCH_META.get(m["type"], {}).get("rumble"):
            for key, var, lo, hi, default in (
                ("entrants", self.rb_entrants, 4, 30, 30),
                ("in_ring", self.rb_inring, 2, 30, 4),
                ("interval", self.rb_interval, 10, 180, 60),
            ):
                try:
                    m[key] = max(lo, min(hi, int(var.get().strip() or default)))
                except ValueError:
                    m[key] = default
            m["rumble_order"] = self.rb_order.get() or "random"
            pe = self.rb_pentry.get().strip()
            if pe.isdigit() and 1 <= int(pe) <= m["entrants"]:
                m["player_entry"] = int(pe)
            else:
                m.pop("player_entry", None)
        else:
            for k in ("entrants", "in_ring", "interval", "rumble_order", "player_entry"):
                m.pop(k, None)

        if not silent:
            self._mark_dirty()
            self._populate_nodes_list()
            self._draw_graph()
            self.validate_current()

    def _pick_arena(self) -> None:
        if not (self.catalog.get("arenas") or []):
            try:
                self.catalog = self.studio.story_catalog()
            except Exception:
                pass
        dlg = ArenaPickerDialog(self, self.catalog, initial=self.m_arena.get())
        self.wait_window(dlg)
        if dlg.result:
            self.m_arena.set(dlg.result)
            self._apply_node_fields()

    # ---- Slots helpers ---------------------------------------------------------------------------------------
    @staticmethod
    def _unpack_slot(entry: Any) -> Tuple[str, int, str]:
        if isinstance(entry, str):
            if "#" in entry:
                w, a = entry.rsplit("#", 1)
                return w, int(a) if a.isdigit() else 0, ""
            return entry, 0, ""
        if isinstance(entry, dict):
            who = entry.get("who") or entry.get("id") or ""
            att = entry.get("attire") or ((entry["costume"] + 1) if isinstance(entry.get("costume"), int) else 0)
            return str(who), int(att or 0), str(entry.get("control") or "")
        return json.dumps(entry), 0, ""

    @staticmethod
    def _pack_slot(who: str, attire: int, control: str) -> Any:
        if control:
            obj: Dict[str, Any] = {"who": who, "control": control}
            if attire:
                obj["attire"] = attire
            return obj
        if attire:
            return f"{who}#{attire}"
        return who

    def _node_slots_ref(self) -> List[Any]:
        nd = self._current_node()
        if nd is None:
            return []
        m = nd.setdefault("match", {})
        if "slots" not in m or not isinstance(m["slots"], list):
            if isinstance(m.get("teams"), list):
                flat = [x for team in m["teams"] if isinstance(team, list) for x in team]
                m["slots"] = flat
                m.pop("teams", None)
            else:
                m["slots"] = []
        return m["slots"]

    def _refresh_slots_tree(self) -> None:
        self.slots_tree.delete(*self.slots_tree.get_children())
        nd = self._current_node()
        if nd is None:
            return
        m = nd.get("match") if isinstance(nd.get("match"), dict) else {}
        slots = m.get("slots") if isinstance(m.get("slots"), list) else (
            [x for t in (m.get("teams") or []) if isinstance(t, list) for x in t]
        )
        for idx, entry in enumerate(slots):
            who, att, ctrl = self._unpack_slot(entry)
            self.slots_tree.insert("", "end", iid=str(idx), values=(f"#{idx + 1}", who, f"Attire {att}" if att else "Default", ctrl or "Auto"))

    def _add_slot(self) -> None:
        if self._current_node() is None:
            return
        roles = list((self.current_data.get("cast") or {}).keys()) if self.current_data else []
        dlg = WrestlerPickerDialog(self, self.catalog, roles, allow_roles=True, allow_control=True, title="Add Match Participant")
        self.wait_window(dlg)
        if not dlg.result:
            return
        self._node_slots_ref().append(self._pack_slot(dlg.result["who"], dlg.result["attire"], dlg.result["control"]))
        self._mark_dirty()
        self._refresh_slots_tree()
        self.validate_current()

    def _edit_slot(self) -> None:
        sel = self.slots_tree.selection()
        if not sel:
            return
        idx = int(sel[0])
        slots = self._node_slots_ref()
        if idx >= len(slots):
            return
        who, att, ctrl = self._unpack_slot(slots[idx])
        roles = list((self.current_data.get("cast") or {}).keys()) if self.current_data else []
        dlg = WrestlerPickerDialog(
            self, self.catalog, roles, allow_roles=True, allow_control=True,
            initial_who=who, initial_attire=att or 1, initial_control=ctrl, title=f"Edit Slot #{idx + 1}",
        )
        self.wait_window(dlg)
        if not dlg.result:
            return
        slots[idx] = self._pack_slot(dlg.result["who"], dlg.result["attire"], dlg.result["control"])
        self._mark_dirty()
        self._refresh_slots_tree()
        self.validate_current()

    def _move_slot(self, delta: int) -> None:
        sel = self.slots_tree.selection()
        if not sel:
            return
        idx = int(sel[0])
        slots = self._node_slots_ref()
        ni = idx + delta
        if 0 <= ni < len(slots):
            slots[idx], slots[ni] = slots[ni], slots[idx]
            self._mark_dirty()
            self._refresh_slots_tree()
            self.slots_tree.selection_set(str(ni))

    def _remove_slot(self) -> None:
        sel = self.slots_tree.selection()
        if not sel:
            return
        slots = self._node_slots_ref()
        idx = int(sel[0])
        if 0 <= idx < len(slots):
            del slots[idx]
            self._mark_dirty()
            self._refresh_slots_tree()
            self.validate_current()

    # ---- Run-ins ---------------------------------------------------------------------------------------------
    def _refresh_runins_tree(self) -> None:
        self.runin_tree.delete(*self.runin_tree.get_children())
        nd = self._current_node()
        if nd is None:
            return
        runins = ((nd.get("match") or {}).get("runins") or []) if isinstance(nd.get("match"), dict) else []
        for idx, ri in enumerate(runins):
            if isinstance(ri, dict):
                self.runin_tree.insert("", "end", iid=str(idx), values=(ri.get("who", ""), ri.get("at", "0:45"), ri.get("side", "enemy")))

    def _add_runin(self) -> None:
        nd = self._current_node()
        if nd is None:
            return
        roles = list((self.current_data.get("cast") or {}).keys()) if self.current_data else []
        dlg = WrestlerPickerDialog(self, self.catalog, roles, allow_roles=True, title="Pick Run-In Wrestler")
        self.wait_window(dlg)
        if not dlg.result:
            return
        who = f"{dlg.result['who']}#{dlg.result['attire']}" if dlg.result["attire"] else dlg.result["who"]
        nd.setdefault("match", {}).setdefault("runins", []).append({"who": who, "at": "0:45", "side": "enemy"})
        self._mark_dirty()
        self._refresh_runins_tree()
        self.validate_current()

    def _remove_runin(self) -> None:
        nd = self._current_node()
        sel = self.runin_tree.selection()
        if nd is None or not sel:
            return
        runins = nd.setdefault("match", {}).setdefault("runins", [])
        idx = int(sel[0])
        if 0 <= idx < len(runins):
            del runins[idx]
            if not runins:
                nd["match"].pop("runins", None)
            self._mark_dirty()
            self._refresh_runins_tree()
            self.validate_current()

    # ---- Tab 3: 3D Cutscenes ---------------------------------------------------------------------------------
    def _refresh_scene_list(self) -> None:
        self.scene_lb.delete(0, "end")
        nd = self._current_node()
        if nd is None:
            return
        steps = nd.get("scene") if isinstance(nd.get("scene"), list) else []
        for idx, st in enumerate(steps):
            if not isinstance(st, dict):
                self.scene_lb.insert("end", f"{idx + 1}. {st}")
                continue
            if "place" in st:
                lbl = f"{idx + 1}. [PLACE] {st['place']} ({len(st.get('cast') or [])} actors)"
            elif "tron" in st:
                lbl = f"{idx + 1}. [TRON:{st.get('tron_mode', 'live')}] {st['tron']}: {(st.get('say') or '')[:32]}"
            elif "ask" in st:
                lbl = f"{idx + 1}. [CHOICE] {st['ask'][:36]}"
            elif "if" in st:
                lbl = f"{idx + 1}. [IF] {st['if']}"
            else:
                lbl = f"{idx + 1}. [{st.get('who', '?')}] {st.get('do', '')} {(st.get('say') or '')[:34]}"
            self.scene_lb.insert("end", lbl)

    def _add_scene_step(self, kind: str) -> None:
        nd = self._current_node()
        if nd is None:
            return
        steps = nd.setdefault("scene", [])
        if kind == "place":
            steps.append({"place": "ring", "cast": [{"who": "player", "at": 1, "do": "stand"}], "camera": "wide"})
        elif kind == "say":
            steps.append({"who": "player", "do": "mic", "camera": "close", "say": "Let's settle this in the ring!"})
        elif kind == "tron":
            steps.append({"tron": "rival", "tron_mode": "live", "do": "mic", "say": "Not so fast, {player}!"})
        elif kind == "ask":
            steps.append({"ask": "How do you respond?", "options": ["Accept the challenge", "Talk trash"], "who": "player"})
        self._mark_dirty()
        self._refresh_scene_list()
        self.scene_lb.selection_clear(0, "end")
        self.scene_lb.selection_set(len(steps) - 1)
        self._on_scene_step_select()
        self.validate_current()

    def _on_scene_step_select(self) -> None:
        nd = self._current_node()
        sel = self.scene_lb.curselection()
        if nd is None or not sel:
            return
        steps = nd.get("scene") or []
        if sel[0] >= len(steps):
            return
        st = steps[sel[0]]
        if isinstance(st, dict):
            self.sc_place.set(st.get("place") or "")
            self.sc_who.set(st.get("who") or "")
            self.sc_do.set(st.get("do") or "")
            self.sc_cam.set(st.get("camera") or "")
            self.sc_tron.set(st.get("tron") or "")
            self.sc_tmode.set(st.get("tron_mode") or "")
            self.sc_say.delete("1.0", "end")
            self.sc_say.insert("1.0", st.get("say") or "")
        self.sc_raw.delete("1.0", "end")
        self.sc_raw.insert("1.0", json.dumps(st, indent=2, ensure_ascii=False))

    def _apply_scene_step_form(self) -> None:
        nd = self._current_node()
        sel = self.scene_lb.curselection()
        if nd is None or not sel:
            return
        idx = sel[0]
        steps = nd.get("scene") or []
        st = dict(steps[idx]) if isinstance(steps[idx], dict) else {}
        for k, var in (
            ("place", self.sc_place), ("who", self.sc_who), ("do", self.sc_do),
            ("camera", self.sc_cam), ("tron", self.sc_tron), ("tron_mode", self.sc_tmode),
        ):
            v = var.get().strip()
            if v:
                st[k] = v
            else:
                st.pop(k, None)
        say = self.sc_say.get("1.0", "end").strip()
        if say:
            st["say"] = say
        else:
            st.pop("say", None)
        steps[idx] = st
        self._mark_dirty()
        self._refresh_scene_list()
        self.scene_lb.selection_set(idx)
        self._on_scene_step_select()
        self.validate_current()

    def _apply_scene_step_raw(self) -> None:
        nd = self._current_node()
        sel = self.scene_lb.curselection()
        if nd is None or not sel:
            return
        idx = sel[0]
        try:
            obj = json.loads(self.sc_raw.get("1.0", "end"))
        except json.JSONDecodeError as exc:
            messagebox.showerror("Invalid Step JSON", str(exc))
            return
        nd["scene"][idx] = obj
        self._mark_dirty()
        self._refresh_scene_list()
        self.scene_lb.selection_set(idx)
        self._on_scene_step_select()
        self.validate_current()

    def _move_scene_step(self, delta: int) -> None:
        nd = self._current_node()
        sel = self.scene_lb.curselection()
        if nd is None or not sel:
            return
        idx = sel[0]
        steps = nd.get("scene") or []
        ni = idx + delta
        if 0 <= ni < len(steps):
            steps[idx], steps[ni] = steps[ni], steps[idx]
            self._mark_dirty()
            self._refresh_scene_list()
            self.scene_lb.selection_set(ni)

    def _del_scene_step(self) -> None:
        nd = self._current_node()
        sel = self.scene_lb.curselection()
        if nd is None or not sel:
            return
        del nd["scene"][sel[0]]
        if not nd["scene"]:
            nd.pop("scene", None)
        self._mark_dirty()
        self._refresh_scene_list()
        self.validate_current()

    def _pick_into_var(self, var: tk.StringVar) -> None:
        roles = list((self.current_data.get("cast") or {}).keys()) if self.current_data else []
        dlg = WrestlerPickerDialog(self, self.catalog, roles, allow_roles=True, initial_who=var.get())
        self.wait_window(dlg)
        if dlg.result:
            ref = f"{dlg.result['who']}#{dlg.result['attire']}" if dlg.result["attire"] else dlg.result["who"]
            var.set(ref)

    # ---- Tab 4: Branches & Interactive Visual Flow Graph -----------------------------------------------------
    def _refresh_branches_tree(self) -> None:
        self.br_tree.delete(*self.br_tree.get_children())
        nd = self._current_node()
        if nd is None:
            return
        self.br_title_var.set(f"BRANCHES FOR NODE: {self.current_node_id}")
        for idx, br in enumerate(nd.get("branches") or []):
            if not isinstance(br, dict):
                continue
            cond = br.get("if") or "(default / else)"
            nxt = br.get("next") or ""
            sv = ", ".join(f"{k}={v}" for k, v in (br.get("set") or {}).items()) if isinstance(br.get("set"), dict) else ""
            post = f"{len(br['scene'])} step(s)" if isinstance(br.get("scene"), list) else ""
            self.br_tree.insert("", "end", iid=str(idx), values=(idx + 1, cond, nxt, sv, post))

    def _on_branch_select(self) -> None:
        nd = self._current_node()
        sel = self.br_tree.selection()
        if nd is None or not sel:
            return
        br = (nd.get("branches") or [])[int(sel[0])]
        self.br_cond.set(br.get("if") or "")
        self.br_next.set(br.get("next") or "end")
        sv = ", ".join(f"{k}={v}" for k, v in (br.get("set") or {}).items()) if isinstance(br.get("set"), dict) else ""
        self.br_set.set(sv)

    def _add_branch(self) -> None:
        nd = self._current_node()
        if nd is None:
            return
        nd.setdefault("branches", []).append({"if": "win", "next": "end"})
        self._mark_dirty()
        self._refresh_branches_tree()
        self._draw_graph()
        self.validate_current()

    def _update_branch(self) -> None:
        nd = self._current_node()
        sel = self.br_tree.selection()
        if nd is None or not sel:
            return
        idx = int(sel[0])
        br = nd["branches"][idx]
        cond = self.br_cond.get().strip()
        if cond:
            br["if"] = cond
        else:
            br.pop("if", None)
        br["next"] = self.br_next.get().strip() or "end"
        sv = self.br_set.get().strip()
        if sv:
            parsed: Dict[str, Any] = {}
            for part in sv.split(","):
                if "=" in part:
                    k, v = part.split("=", 1)
                    k, v = k.strip(), v.strip()
                    if k:
                        parsed[k] = int(v) if re.fullmatch(r"-?\d+", v) else v
            if parsed:
                br["set"] = parsed
        else:
            br.pop("set", None)
        self._mark_dirty()
        self._refresh_branches_tree()
        self.br_tree.selection_set(str(idx))
        self._draw_graph()
        self.validate_current()

    def _move_branch(self, delta: int) -> None:
        nd = self._current_node()
        sel = self.br_tree.selection()
        if nd is None or not sel:
            return
        idx = int(sel[0])
        brs = nd.get("branches") or []
        ni = idx + delta
        if 0 <= ni < len(brs):
            brs[idx], brs[ni] = brs[ni], brs[idx]
            self._mark_dirty()
            self._refresh_branches_tree()
            self.br_tree.selection_set(str(ni))
            self._draw_graph()

    def _del_branch(self) -> None:
        nd = self._current_node()
        sel = self.br_tree.selection()
        if nd is None or not sel:
            return
        del nd["branches"][int(sel[0])]
        self._mark_dirty()
        self._refresh_branches_tree()
        self._draw_graph()
        self.validate_current()

    def _reset_graph_layout(self) -> None:
        self._graph_pos.clear()
        self._draw_graph()

    def _ensure_graph_positions(self) -> None:
        if self.current_data is None:
            return
        nodes = self.current_data.get("nodes") or {}
        all_ids = list(nodes.keys()) + ["end", "gameover"]
        cols = max(1, min(4, len(nodes)))
        for idx, nid in enumerate(all_ids):
            if nid not in self._graph_pos:
                if nid == "end":
                    self._graph_pos[nid] = (140 + cols * 220, 90)
                elif nid == "gameover":
                    self._graph_pos[nid] = (140 + cols * 220, 220)
                else:
                    r, c = divmod(idx, cols)
                    self._graph_pos[nid] = (110 + c * 220, 90 + r * 120)

    def _draw_graph(self) -> None:
        cv = self.graph_canvas
        cv.delete("all")
        if self.current_data is None:
            return
        self._ensure_graph_positions()
        nodes = self.current_data.get("nodes") or {}
        start = self.current_data.get("start") or next(iter(nodes), None)
        W, H = 165, 58

        # Draw edges first
        for nid, nd in nodes.items():
            if not isinstance(nd, dict) or nid not in self._graph_pos:
                continue
            x1, y1 = self._graph_pos[nid]
            for b_idx, br in enumerate(nd.get("branches") or []):
                if not isinstance(br, dict):
                    continue
                tgt = br.get("next")
                if tgt not in self._graph_pos:
                    continue
                x2, y2 = self._graph_pos[tgt]
                cond = (br.get("if") or "else").lower()
                color = GREEN if "win" in cond else (ACCENT_HOVER if "loss" in cond or tgt == "gameover" else AMBER)
                off = (b_idx - 0.5) * 14
                mx, my = (x1 + x2) / 2, (y1 + y2) / 2 + off
                cv.create_line(x1, y1, mx, my, x2, y2, smooth=True, fill=color, width=2, arrow=tk.LAST)
                cv.create_text(mx, my - 9, text=cond[:14], fill=color, font=("Segoe UI", 8, "bold"))

        # Draw node cards
        for nid in list(nodes.keys()) + ["end", "gameover"]:
            if nid not in self._graph_pos:
                continue
            x, y = self._graph_pos[nid]
            is_sel = nid == self.current_node_id
            if nid == "end":
                fill, outline, sub = "#163325", GREEN, "STORY COMPLETE"
            elif nid == "gameover":
                fill, outline, sub = "#38181A", ACCENT, "GAME OVER"
            else:
                nd = nodes[nid] if isinstance(nodes[nid], dict) else {}
                mt = ((nd.get("match") or {}).get("type") or "scene") if isinstance(nd.get("match"), dict) else "scene"
                fill = "#1F2937" if is_sel else CARD
                outline = BLUE if is_sel else (GREEN if nid == start else BORDER)
                sub = f"{'★ START • ' if nid == start else ''}{mt}"
            cv.create_rectangle(x - W / 2, y - H / 2, x + W / 2, y + H / 2, fill=fill, outline=outline, width=3 if is_sel else 1.5, tags=("node", f"n:{nid}"))
            cv.create_text(x, y - 9, text=nid[:20], fill="#FFFFFF", font=("Consolas", 9, "bold"), tags=("node", f"n:{nid}"))
            cv.create_text(x, y + 11, text=sub[:24], fill=MUTED, font=("Segoe UI", 8), tags=("node", f"n:{nid}"))

    def _graph_hit(self, x: float, y: float) -> Optional[str]:
        for nid, (nx, ny) in self._graph_pos.items():
            if abs(x - nx) <= 84 and abs(y - ny) <= 30:
                return nid
        return None

    def _graph_on_down(self, ev) -> None:
        hit = self._graph_hit(ev.x, ev.y)
        self._drag_node = hit
        if hit:
            nx, ny = self._graph_pos[hit]
            self._drag_off = (nx - ev.x, ny - ev.y)
            if self.current_data and hit in (self.current_data.get("nodes") or {}):
                self._apply_node_fields(silent=True)
                self.current_node_id = hit
                self._populate_nodes_list()
                self._populate_node_ui()
                self._draw_graph()

    def _graph_on_drag(self, ev) -> None:
        if not self._drag_node:
            return
        ox, oy = self._drag_off
        self._graph_pos[self._drag_node] = (max(90, ev.x + ox), max(40, ev.y + oy))
        self._draw_graph()

    def _graph_on_up(self, _ev) -> None:
        self._drag_node = None

    # ---- Tab 5: Raw JSON Sync --------------------------------------------------------------------------------
    def _on_tab_changed(self) -> None:
        tab = self.nb.index("current")
        if tab == 3:
            self._draw_graph()
        elif tab == 4:
            self._apply_story_meta(silent=True)
            self._apply_node_fields(silent=True)
            self._refresh_raw_json()

    def _refresh_raw_json(self) -> None:
        if self.current_data is None:
            return
        self.raw_txt.delete("1.0", "end")
        self.raw_txt.insert("1.0", json.dumps(self.current_data, indent=2, ensure_ascii=False))

    def _format_raw_json(self) -> None:
        try:
            obj = json.loads(self.raw_txt.get("1.0", "end"))
        except json.JSONDecodeError as exc:
            messagebox.showerror("Invalid JSON", str(exc))
            return
        self.raw_txt.delete("1.0", "end")
        self.raw_txt.insert("1.0", json.dumps(obj, indent=2, ensure_ascii=False))

    def _apply_raw_json(self) -> None:
        try:
            obj = json.loads(self.raw_txt.get("1.0", "end"))
        except json.JSONDecodeError as exc:
            messagebox.showerror("Invalid JSON", str(exc))
            return
        if not isinstance(obj, dict):
            messagebox.showerror("Invalid Story", "Top-level JSON must be an object.")
            return
        self.current_data = obj
        nodes = obj.get("nodes") if isinstance(obj.get("nodes"), dict) else {}
        if self.current_node_id not in nodes:
            self.current_node_id = obj.get("start") if obj.get("start") in nodes else next(iter(nodes), None)
        self._mark_dirty()
        self._populate_story_ui()
        self._populate_nodes_list()
        self._populate_node_ui()
        self._draw_graph()
        self.validate_current()

    # ---- Live Validation -------------------------------------------------------------------------------------
    def validate_current(self) -> None:
        self.val_list.delete(0, "end")
        if self.current_data is None:
            return
        checked = self.studio.validate("story", self.current_data)
        issues = checked.get("issues") or []
        errs = [i for i in issues if i.get("severity") == "error"]
        warns = [i for i in issues if i.get("severity") == "warning"]
        if not errs:
            self.val_summary_var.set(f"VALID — 0 errors, {len(warns)} warning(s)")
            self.val_summary_lbl.configure(foreground=GREEN if not warns else AMBER)
        else:
            self.val_summary_var.set(f"{len(errs)} ERROR(S), {len(warns)} warning(s)")
            self.val_summary_lbl.configure(foreground=ACCENT_HOVER)
        for it in errs + warns:
            sev = (it.get("severity") or "").upper()
            self.val_list.insert("end", f"[{sev}] {it.get('code', '')}: {it.get('message', '')}")
        if not errs and not warns:
            self.val_list.insert("end", "All story schema, wrestler, arena, and branch checks passed!")

    # ---- Utility ---------------------------------------------------------------------------------------------
    def _prompt_text(self, title: str, prompt: str, default: str = "") -> Optional[str]:
        dlg = tk.Toplevel(self)
        dlg.title(title)
        dlg.geometry("380x130")
        dlg.resizable(False, False)
        dlg.configure(bg=BG)
        dlg.transient(self)
        dlg.grab_set()
        res: List[Optional[str]] = [None]
        f = ttk.Frame(dlg, style="Panel.TFrame", padding=14)
        f.pack(fill="both", expand=True)
        ttk.Label(f, text=prompt, style="Panel.TLabel").pack(anchor="w")
        var = tk.StringVar(value=default)
        e = tk.Entry(f, textvariable=var, bg=INPUT_BG, fg=FG, insertbackground=FG, relief="flat", font=("Segoe UI", 10))
        e.pack(fill="x", pady=(6, 12), ipady=4)
        e.focus_set()

        def _ok(_e=None):
            res[0] = var.get()
            dlg.destroy()

        e.bind("<Return>", _ok)
        bf = ttk.Frame(f, style="Panel.TFrame")
        bf.pack(fill="x")
        ttk.Button(bf, text="Cancel", style="Secondary.TButton", command=dlg.destroy).pack(side="right")
        ttk.Button(bf, text="OK", style="Accent.TButton", command=_ok).pack(side="right", padx=(0, 8))
        self.wait_window(dlg)
        return res[0]

    def _on_close(self) -> None:
        if self.dirty and not messagebox.askyesno("Unsaved Changes", "You have unsaved changes. Quit anyway?"):
            return
        self.destroy()


def main(argv: Optional[List[str]] = None) -> int:
    import argparse

    if sys.platform == "win32":
        try:
            ctypes.windll.shcore.SetProcessDpiAwareness(1)
        except Exception:
            pass
    ap = argparse.ArgumentParser(description="Ultimate No Mercy — Native Desktop Custom Story Creator")
    ap.add_argument("--game-dir", default=None, help="Game directory holding wrestlers/, arenas/, stories/")
    args = ap.parse_args(argv)
    game_dir = args.game_dir or SRV.default_game_dir()
    app = StoryCreatorApp(game_dir)
    app.mainloop()
    return 0


if __name__ == "__main__":
    sys.exit(main())
