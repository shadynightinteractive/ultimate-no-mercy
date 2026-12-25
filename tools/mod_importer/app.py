"""Standalone Desktop Mod Importer App for Ultimate No Mercy.

Clean dark-themed tkinter GUI (zero external dependencies) that uses the exact
same universal scanner & additive extractor backend as the main game's startup
mod detector.

Features:
  - Auto-lists all mods discovered in mods/ AND roms/ (ignoring official stock ROMs)
  - Browse / Add Mod... button for any .zip, extracted mod folder, or N64 ROM hack
  - Dual-tab searchable checklists: Wrestlers + Arenas
  - Badges per item: HD texture count, custom move hacks, 3D part hacks, portrait
  - "Skip Unchanged Stock Slots" toggle + Select All / Select None
  - Auto Import All OR Import Selected with live progress bar & log
  - Marks remaining mods skipped if user clicks Skip (when launched from startup prompt)
"""
from __future__ import annotations

import os
import sys
import threading
import tkinter as tk
from tkinter import filedialog, messagebox, ttk
from typing import Dict, List, Optional, Sequence

from .importer import (
    ImportReport,
    detect_new_mod_paths,
    import_mod,
    load_ledger,
    mark_mods_skipped,
)
from .scanner import (
    ModManifest,
    discover_mod_paths,
    find_stock_rom,
    scan_mod,
)


# Dark Attitude-Era-inspired clean studio palette
BG = "#14161B"
PANEL = "#1C1F26"
CARD = "#242833"
BORDER = "#313746"
FG = "#E8ECF4"
MUTED = "#98A2B3"
ACCENT = "#D93829"       # Classic Attitude red
ACCENT_HOVER = "#F04838"
GREEN = "#2ECC71"
BLUE = "#3B82F6"


class ModImporterApp(tk.Tk):
    def __init__(
        self,
        game_dir: str,
        initial_mod_paths: Optional[Sequence[str]] = None,
        new_only: bool = False,
    ):
        super().__init__()
        self.game_dir = os.path.abspath(game_dir)
        self.new_only = new_only
        self.stock_nm = find_stock_rom(self.game_dir, "nomercy")
        self.stock_wm = find_stock_rom(self.game_dir, "wm2000")

        self.mod_paths: List[str] = []
        self.manifests: Dict[str, ModManifest] = {}     # mod_path -> ModManifest
        self.w_vars: Dict[str, Dict[str, tk.BooleanVar]] = {}  # mod_path -> {wkey: var}
        self.a_vars: Dict[str, Dict[str, tk.BooleanVar]] = {}  # mod_path -> {akey: var}
        self.current_path: Optional[str] = None
        self.busy = False

        self.title("Ultimate No Mercy — Universal Mod Importer")
        self.geometry("1120x740")
        self.minsize(920, 620)
        self.configure(bg=BG)

        self._setup_style()
        self._build_ui()

        # Populate initial mod list
        if initial_mod_paths:
            self.mod_paths = [os.path.abspath(p) for p in initial_mod_paths if os.path.exists(p)]
        elif new_only:
            self.mod_paths = detect_new_mod_paths(self.game_dir)
        else:
            self.mod_paths = discover_mod_paths(self.game_dir)

        self._refresh_mod_listbox()
        if self.mod_paths:
            self.mod_list.selection_set(0)
            self._on_mod_select()
        else:
            self._log(
                f"No mods found in {os.path.join(self.game_dir, 'mods')} or {os.path.join(self.game_dir, 'roms')}.\n"
                "Drop .zip texture packs, extracted mod folders, or N64 ROM hacks into mods/ or roms/, "
                "or click 'Add Mod...' above."
            )

    def _setup_style(self):
        st = ttk.Style(self)
        try:
            st.theme_use("clam")
        except Exception:
            pass
        st.configure(".", background=BG, foreground=FG, fieldbackground=PANEL, font=("Segoe UI", 10))
        st.configure("TFrame", background=BG)
        st.configure("Panel.TFrame", background=PANEL)
        st.configure("TLabel", background=BG, foreground=FG)
        st.configure("Panel.TLabel", background=PANEL, foreground=FG)
        st.configure("Muted.TLabel", background=PANEL, foreground=MUTED, font=("Segoe UI", 9))
        st.configure("Title.TLabel", background=BG, foreground=FG, font=("Segoe UI", 15, "bold"))
        st.configure("Sub.TLabel", background=BG, foreground=MUTED, font=("Segoe UI", 9))
        st.configure("TNotebook", background=PANEL, borderwidth=0)
        st.configure("TNotebook.Tab", background=CARD, foreground=MUTED, padding=(14, 7), font=("Segoe UI", 10, "bold"))
        st.map("TNotebook.Tab", background=[("selected", ACCENT)], foreground=[("selected", "#FFFFFF")])
        st.configure("Accent.TButton", background=ACCENT, foreground="#FFFFFF", padding=(14, 8), font=("Segoe UI", 10, "bold"), borderwidth=0)
        st.map("Accent.TButton", background=[("active", ACCENT_HOVER), ("disabled", "#4A2A28")])
        st.configure("Secondary.TButton", background=CARD, foreground=FG, padding=(12, 7), font=("Segoe UI", 9), borderwidth=0)
        st.map("Secondary.TButton", background=[("active", BORDER)])
        st.configure("TCheckbutton", background=PANEL, foreground=FG)
        st.configure("Horizontal.TProgressbar", troughcolor=CARD, background=ACCENT, thickness=10)

    def _build_ui(self):
        # Header bar
        hdr = ttk.Frame(self, padding=(16, 12, 16, 8))
        hdr.pack(fill="x")
        left_h = ttk.Frame(hdr)
        left_h.pack(side="left", fill="x", expand=True)
        ttk.Label(left_h, text="ULTIMATE NO MERCY — MOD IMPORTER", style="Title.TLabel").pack(anchor="w")
        sub = f"Game Folder: {self.game_dir}   |   100% Additive & Isolated (Stock wrestlers, moves & arenas never overwritten)"
        ttk.Label(left_h, text=sub, style="Sub.TLabel").pack(anchor="w", pady=(2, 0))

        right_h = ttk.Frame(hdr)
        right_h.pack(side="right")
        ttk.Button(right_h, text="+ Add Mod File...", style="Secondary.TButton", command=self._browse_file).pack(side="left", padx=4)
        ttk.Button(right_h, text="+ Add Mod Folder...", style="Secondary.TButton", command=self._browse_folder).pack(side="left", padx=4)
        ttk.Button(right_h, text="Change Game Dir...", style="Secondary.TButton", command=self._change_game_dir).pack(side="left", padx=4)

        # Main split pane
        body = ttk.Frame(self, padding=(16, 4, 16, 8))
        body.pack(fill="both", expand=True)

        # Left column: Detected Mods list
        left = ttk.Frame(body, style="Panel.TFrame", padding=10, width=300)
        left.pack(side="left", fill="y", padx=(0, 10))
        left.pack_propagate(False)

        ttk.Label(left, text="Detected Mods (mods/ & roms/)", style="Panel.TLabel", font=("Segoe UI", 10, "bold")).pack(anchor="w", pady=(0, 6))
        self.mod_list = tk.Listbox(
            left, bg=CARD, fg=FG, selectbackground=ACCENT, selectforeground="#FFFFFF",
            borderwidth=0, highlightthickness=1, highlightcolor=BORDER, highlightbackground=BORDER,
            font=("Segoe UI", 10), activestyle="none", exportselection=False,
        )
        self.mod_list.pack(fill="both", expand=True)
        self.mod_list.bind("<<ListboxSelect>>", lambda e: self._on_mod_select())

        mod_btns = ttk.Frame(left, style="Panel.TFrame")
        mod_btns.pack(fill="x", pady=(8, 0))
        ttk.Button(mod_btns, text="Rescan Folders", style="Secondary.TButton", command=self._rescan_folders).pack(side="left", fill="x", expand=True, padx=(0, 4))
        if self.new_only:
            ttk.Button(mod_btns, text="Skip Remaining", style="Secondary.TButton", command=self._skip_all_new).pack(side="left", fill="x", expand=True)

        # Right column: Selected Mod Inspector + Dual-Tab Checklist
        right = ttk.Frame(body, style="Panel.TFrame", padding=12)
        right.pack(side="left", fill="both", expand=True)

        self.mod_title_var = tk.StringVar(value="Select a mod on the left to inspect its wrestlers & arenas")
        self.mod_meta_var = tk.StringVar(value="")
        ttk.Label(right, textvariable=self.mod_title_var, style="Panel.TLabel", font=("Segoe UI", 12, "bold")).pack(anchor="w")
        ttk.Label(right, textvariable=self.mod_meta_var, style="Muted.TLabel").pack(anchor="w", pady=(2, 8))

        # Filter & quick-select bar
        ctrl = ttk.Frame(right, style="Panel.TFrame")
        ctrl.pack(fill="x", pady=(0, 8))
        ttk.Label(ctrl, text="Search:", style="Panel.TLabel").pack(side="left", padx=(0, 6))
        self.search_var = tk.StringVar()
        self.search_var.trace_add("write", lambda *_: self._render_current_tabs())
        ent = tk.Entry(
            ctrl, textvariable=self.search_var, bg=CARD, fg=FG, insertbackground=FG,
            relief="flat", highlightthickness=1, highlightbackground=BORDER, highlightcolor=ACCENT,
            font=("Segoe UI", 10), width=26,
        )
        ent.pack(side="left", ipady=4, padx=(0, 12))

        self.skip_unchanged_var = tk.BooleanVar(value=True)
        ttk.Checkbutton(
            ctrl, text="Hide Unchanged Stock Slots", variable=self.skip_unchanged_var,
            command=self._render_current_tabs,
        ).pack(side="left", padx=(0, 12))

        ttk.Button(ctrl, text="Select All", style="Secondary.TButton", command=lambda: self._set_all_visible(True)).pack(side="right", padx=2)
        ttk.Button(ctrl, text="Select None", style="Secondary.TButton", command=lambda: self._set_all_visible(False)).pack(side="right", padx=2)

        # Dual-Tab Notebook (Wrestlers | Arenas)
        self.nb = ttk.Notebook(right)
        self.nb.pack(fill="both", expand=True)

        self.w_tab = ttk.Frame(self.nb, style="Panel.TFrame")
        self.a_tab = ttk.Frame(self.nb, style="Panel.TFrame")
        self.nb.add(self.w_tab, text="Wrestlers (0)")
        self.nb.add(self.a_tab, text="Arenas (0)")

        self.w_canvas, self.w_inner = self._make_scrollable(self.w_tab)
        self.a_canvas, self.a_inner = self._make_scrollable(self.a_tab)

        # Bottom bar: progress + action buttons + log
        foot = ttk.Frame(self, padding=(16, 4, 16, 14))
        foot.pack(fill="x")

        act = ttk.Frame(foot)
        act.pack(fill="x", pady=(0, 6))
        self.status_var = tk.StringVar(value="Ready.")
        ttk.Label(act, textvariable=self.status_var, style="Sub.TLabel").pack(side="left", fill="x", expand=True)

        self.btn_auto = ttk.Button(act, text="Auto Import All Mods", style="Secondary.TButton", command=self._auto_import_all)
        self.btn_auto.pack(side="right", padx=(6, 0))
        self.btn_import = ttk.Button(act, text="Import Selected", style="Accent.TButton", command=self._import_selected)
        self.btn_import.pack(side="right")

        self.progress = ttk.Progressbar(foot, mode="determinate", style="Horizontal.TProgressbar")
        self.progress.pack(fill="x", pady=(0, 6))

        self.log_box = tk.Text(
            foot, height=5, bg=PANEL, fg=MUTED, borderwidth=0, highlightthickness=1,
            highlightbackground=BORDER, font=("Consolas", 9), state="disabled",
        )
        self.log_box.pack(fill="x")

    def _make_scrollable(self, parent):
        canvas = tk.Canvas(parent, bg=CARD, highlightthickness=0)
        sb = ttk.Scrollbar(parent, orient="vertical", command=canvas.yview)
        inner = ttk.Frame(canvas, style="Panel.TFrame")
        inner.configure(style="Panel.TFrame")
        win = canvas.create_window((0, 0), window=inner, anchor="nw")
        canvas.configure(yscrollcommand=sb.set)
        inner.bind("<Configure>", lambda e: canvas.configure(scrollregion=canvas.bbox("all")))
        canvas.bind("<Configure>", lambda e: canvas.itemconfigure(win, width=e.width))

        def _on_wheel(ev):
            canvas.yview_scroll(int(-1 * (ev.delta / 120)), "units")
        canvas.bind("<Enter>", lambda e: canvas.bind_all("<MouseWheel>", _on_wheel))
        canvas.bind("<Leave>", lambda e: canvas.unbind_all("<MouseWheel>"))

        canvas.pack(side="left", fill="both", expand=True)
        sb.pack(side="right", fill="y")
        return canvas, inner

    def _log(self, msg: str):
        self.log_box.configure(state="normal")
        self.log_box.insert("end", msg + "\n")
        self.log_box.see("end")
        self.log_box.configure(state="disabled")

    def _refresh_mod_listbox(self):
        ledger = load_ledger(self.game_dir).get("mods", {})
        self.mod_list.delete(0, "end")
        for mp in self.mod_paths:
            bn = os.path.basename(mp.rstrip("\\/"))
            status = ""
            for ent in ledger.values():
                if os.path.abspath(ent.get("source_path", "")) == os.path.abspath(mp):
                    st = ent.get("status", "")
                    if st == "imported":
                        status = " [Imported]"
                    elif st == "partial":
                        status = " [Partial]"
                    elif st == "skipped":
                        status = " [Skipped]"
                    break
            self.mod_list.insert("end", f"{bn}{status}")

    def _rescan_folders(self):
        if self.busy:
            return
        self.mod_paths = discover_mod_paths(self.game_dir)
        self._refresh_mod_listbox()
        self._log(f"Rescanned mods/ and roms/: {len(self.mod_paths)} mod(s) found.")
        if self.mod_paths:
            self.mod_list.selection_set(0)
            self._on_mod_select()

    def _browse_file(self):
        if self.busy:
            return
        p = filedialog.askopenfilename(
            title="Select Mod Archive or N64 ROM Hack",
            filetypes=[("Mod Archives & N64 ROMs", "*.zip *.z64 *.n64 *.v64"), ("All Files", "*.*")],
        )
        if p and os.path.abspath(p) not in self.mod_paths:
            self.mod_paths.insert(0, os.path.abspath(p))
            self._refresh_mod_listbox()
            self.mod_list.selection_clear(0, "end")
            self.mod_list.selection_set(0)
            self._on_mod_select()

    def _browse_folder(self):
        if self.busy:
            return
        p = filedialog.askdirectory(title="Select Extracted Mod Folder")
        if p and os.path.abspath(p) not in self.mod_paths:
            self.mod_paths.insert(0, os.path.abspath(p))
            self._refresh_mod_listbox()
            self.mod_list.selection_clear(0, "end")
            self.mod_list.selection_set(0)
            self._on_mod_select()

    def _change_game_dir(self):
        if self.busy:
            return
        p = filedialog.askdirectory(title="Select Ultimate No Mercy Folder", initialdir=self.game_dir)
        if p:
            self.game_dir = os.path.abspath(p)
            self.stock_nm = find_stock_rom(self.game_dir, "nomercy")
            self.stock_wm = find_stock_rom(self.game_dir, "wm2000")
            self._rescan_folders()

    def _on_mod_select(self):
        sel = self.mod_list.curselection()
        if not sel:
            return
        mp = self.mod_paths[sel[0]]
        self.current_path = mp
        if mp in self.manifests:
            self._render_current_tabs()
            return
        self.mod_title_var.set(f"Scanning {os.path.basename(mp)} ...")
        self.mod_meta_var.set("Please wait (reading saves, textures, move hacks, or ROM tables)...")
        self.status_var.set(f"Scanning {os.path.basename(mp)}...")

        def worker():
            try:
                man = scan_mod(mp, stock_nm_path=self.stock_nm, stock_wm_path=self.stock_wm)
                self.after(0, lambda: self._on_scan_done(mp, man, None))
            except Exception as exc:
                self.after(0, lambda: self._on_scan_done(mp, None, str(exc)))

        threading.Thread(target=worker, daemon=True).start()

    def _on_scan_done(self, mp: str, man: Optional[ModManifest], err: Optional[str]):
        if err or man is None:
            self.mod_title_var.set(os.path.basename(mp))
            self.mod_meta_var.set(f"Scan failed: {err}")
            self._log(f"[ERROR] Scan failed for {os.path.basename(mp)}: {err}")
            return
        self.manifests[mp] = man
        # Default selection: all modified wrestlers + all arenas
        self.w_vars[mp] = {w.key: tk.BooleanVar(value=w.modified_vs_stock) for w in man.wrestlers}
        self.a_vars[mp] = {a.key: tk.BooleanVar(value=True) for a in man.arenas}
        self._log(
            f"Scanned '{man.display_name}': {len(man.wrestlers)} wrestlers, "
            f"{len(man.arenas)} arenas ({man.kind} / {man.engine})."
        )
        if self.current_path == mp:
            self._render_current_tabs()
        self.status_var.set("Ready.")

    def _render_current_tabs(self):
        mp = self.current_path
        if not mp or mp not in self.manifests:
            return
        man = self.manifests[mp]
        q = self.search_var.get().strip().lower()
        hide_unch = self.skip_unchanged_var.get()

        self.mod_title_var.set(man.display_name)
        kind_label = {
            "save_hires": "Save + HD Texture Pack",
            "hybrid_rom_hires": "Hybrid ROM Hack + HD Texture Pack",
            "rom_hack": f"AKI ROM Hack ({man.engine.upper()})",
        }.get(man.kind, man.kind)
        self.mod_meta_var.set(
            f"{kind_label}   •   {len(man.wrestlers)} Wrestlers   •   {len(man.arenas)} Arenas   •   {man.source_path}"
        )

        # Rebuild Wrestlers checklist
        for child in self.w_inner.winfo_children():
            child.destroy()
        w_shown = 0
        w_vars = self.w_vars[mp]
        for w in man.wrestlers:
            if hide_unch and not w.modified_vs_stock:
                continue
            if q and q not in w.name.lower() and q not in w.brand_group.lower():
                continue
            w_shown += 1
            row = tk.Frame(self.w_inner, bg=CARD if (w_shown % 2) else PANEL, padx=8, pady=4)
            row.pack(fill="x", pady=1)
            cb = tk.Checkbutton(
                row, text=w.name, variable=w_vars[w.key], bg=row["bg"], fg=FG,
                selectcolor=BG, activebackground=row["bg"], activeforeground=FG,
                font=("Segoe UI", 10, "bold"), anchor="w",
            )
            cb.pack(side="left")

            badges: List[str] = []
            if w.brand_group:
                badges.append(w.brand_group)
            if w.hires_png_count:
                badges.append(f"{w.hires_png_count} HD tex")
            if w.move_hack_count:
                badges.append(f"{w.move_hack_count} custom moves")
            if w.part_override_count:
                badges.append(f"{w.part_override_count} 3D parts")
            if w.has_portrait:
                badges.append("Portrait")
            if not w.modified_vs_stock:
                badges.append("Unchanged stock")
            tk.Label(row, text="  •  ".join(badges), bg=row["bg"], fg=MUTED, font=("Segoe UI", 9)).pack(side="right")

        self.nb.tab(0, text=f"Wrestlers ({w_shown})")

        # Rebuild Arenas checklist
        for child in self.a_inner.winfo_children():
            child.destroy()
        a_shown = 0
        a_vars = self.a_vars[mp]
        for a in man.arenas:
            if q and q not in a.name.lower():
                continue
            a_shown += 1
            row = tk.Frame(self.a_inner, bg=CARD if (a_shown % 2) else PANEL, padx=8, pady=5)
            row.pack(fill="x", pady=1)
            cb = tk.Checkbutton(
                row, text=a.name, variable=a_vars[a.key], bg=row["bg"], fg=FG,
                selectcolor=BG, activebackground=row["bg"], activeforeground=FG,
                font=("Segoe UI", 10, "bold"), anchor="w",
            )
            cb.pack(side="left")
            badges = [f"Base: {a.based_on}", f"{a.hires_png_count} HD tex"]
            if a.has_preview:
                badges.append("Preview")
            tk.Label(row, text="  •  ".join(badges), bg=row["bg"], fg=MUTED, font=("Segoe UI", 9)).pack(side="right")

        self.nb.tab(1, text=f"Arenas ({a_shown})")

    def _set_all_visible(self, state: bool):
        mp = self.current_path
        if not mp or mp not in self.manifests:
            return
        man = self.manifests[mp]
        q = self.search_var.get().strip().lower()
        tab_idx = self.nb.index(self.nb.select())
        if tab_idx == 0:
            hide_unch = self.skip_unchanged_var.get()
            for w in man.wrestlers:
                if hide_unch and not w.modified_vs_stock:
                    continue
                if q and q not in w.name.lower() and q not in w.brand_group.lower():
                    continue
                self.w_vars[mp][w.key].set(state)
        else:
            for a in man.arenas:
                if q and q not in a.name.lower():
                    continue
                self.a_vars[mp][a.key].set(state)

    def _set_busy(self, busy: bool):
        self.busy = busy
        st = "disabled" if busy else "normal"
        self.btn_import.configure(state=st)
        self.btn_auto.configure(state=st)

    def _import_selected(self):
        mp = self.current_path
        if self.busy or not mp or mp not in self.manifests:
            return
        man = self.manifests[mp]
        sel_w = [k for k, v in self.w_vars[mp].items() if v.get()]
        sel_a = [k for k, v in self.a_vars[mp].items() if v.get()]
        if not sel_w and not sel_a:
            messagebox.showinfo("Nothing Selected", "Check at least one wrestler or arena to import.")
            return

        self._set_busy(True)
        self.progress["value"] = 0
        self._log(f"Starting import from '{man.display_name}': {len(sel_w)} wrestlers, {len(sel_a)} arenas...")

        def worker():
            try:
                rep = import_mod(
                    man,
                    self.game_dir,
                    selected_wrestlers=sel_w,
                    selected_arenas=sel_a,
                    skip_unchanged=False,
                    progress_cb=lambda c, t, m: self.after(0, lambda: self._on_progress(c, t, m)),
                )
                self.after(0, lambda: self._on_import_finished([rep], None))
            except Exception as exc:
                self.after(0, lambda: self._on_import_finished([], str(exc)))

        threading.Thread(target=worker, daemon=True).start()

    def _auto_import_all(self):
        if self.busy or not self.mod_paths:
            return
        if not messagebox.askyesno(
            "Auto Import All Mods",
            f"Import all modified wrestlers & arenas from {len(self.mod_paths)} mod(s) into:\n{self.game_dir}\n\n"
            "Stock wrestlers, moves, and arenas will NOT be overwritten.",
        ):
            return
        self._set_busy(True)
        self.progress["value"] = 0
        paths_copy = list(self.mod_paths)
        skip_unch = self.skip_unchanged_var.get()

        def worker():
            reports: List[ImportReport] = []
            try:
                for i, mp in enumerate(paths_copy, 1):
                    self.after(0, lambda m=mp, idx=i: self._log(f"[{idx}/{len(paths_copy)}] Scanning {os.path.basename(m)}..."))
                    man = self.manifests.get(mp) or scan_mod(mp, stock_nm_path=self.stock_nm, stock_wm_path=self.stock_wm)
                    self.manifests[mp] = man
                    rep = import_mod(
                        man,
                        self.game_dir,
                        skip_unchanged=skip_unch,
                        progress_cb=lambda c, t, msg, idx=i: self.after(
                            0, lambda: self._on_progress(c, t, f"({idx}/{len(paths_copy)}) {msg}")
                        ),
                    )
                    reports.append(rep)
                self.after(0, lambda: self._on_import_finished(reports, None))
            except Exception as exc:
                self.after(0, lambda: self._on_import_finished(reports, str(exc)))

        threading.Thread(target=worker, daemon=True).start()

    def _on_progress(self, cur: int, tot: int, msg: str):
        pct = int((cur * 100) / max(1, tot))
        self.progress["value"] = pct
        self.status_var.set(f"{msg} ({cur}/{tot})")

    def _on_import_finished(self, reports: List[ImportReport], err: Optional[str]):
        self._set_busy(False)
        self.progress["value"] = 100
        self._refresh_mod_listbox()
        if err:
            self._log(f"[ERROR] {err}")
            messagebox.showerror("Import Error", err)
            return
        tw = sum(r.wrestlers_imported for r in reports)
        ta = sum(r.arenas_imported for r in reports)
        th = sum(r.hires_files_written for r in reports)
        tm = sum(r.custom_moves_baked for r in reports)
        tp = sum(r.part_overrides_written for r in reports)
        summary = (
            f"Import complete!\n\n"
            f"• Wrestlers imported: {tw}\n"
            f"• Arenas imported: {ta}\n"
            f"• HD textures saved: {th}\n"
            f"• Custom moves baked: {tm}\n"
            f"• 3D part hacks isolated: {tp}"
        )
        self._log(f"DONE: {tw} wrestlers, {ta} arenas, {th} HD textures, {tm} custom moves, {tp} 3D part hacks.")
        self.status_var.set("Import complete!")
        messagebox.showinfo("Import Complete", summary)

    def _skip_all_new(self):
        if self.busy:
            return
        mark_mods_skipped(self.game_dir, self.mod_paths)
        self.destroy()


def launch_gui(
    game_dir: str = ".",
    initial_mod_paths: Optional[Sequence[str]] = None,
    new_only: bool = False,
) -> int:
    app = ModImporterApp(game_dir=game_dir, initial_mod_paths=initial_mod_paths, new_only=new_only)
    app.mainloop()
    return 0


if __name__ == "__main__":
    # Support direct launch: python tools/mod_importer/app.py [--game-dir ...]
    gd = "."
    new_only = False
    mods: List[str] = []
    args = sys.argv[1:]
    i = 0
    while i < len(args):
        if args[i] == "--game-dir" and i + 1 < len(args):
            gd = args[i + 1]
            i += 2
        elif args[i] == "--new-only":
            new_only = True
            i += 1
        elif args[i] == "--mods":
            i += 1
            while i < len(args) and not args[i].startswith("--"):
                mods.append(args[i])
                i += 1
        else:
            i += 1
    raise SystemExit(launch_gui(game_dir=gd, initial_mod_paths=mods or None, new_only=new_only))
