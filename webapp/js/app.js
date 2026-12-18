// Main Vexi Web App Coordinator (1:1 with FlagMakerWindow + StartupWindow + PWA)

import {
  computeFlagDimensions,
  createCircleObject,
  createRectObject,
  createSvgObject,
  exportFlagToPngBlob,
  exportFlagToSvgString,
  flagProjectFromJson,
  flagProjectToJson,
  genObjectId,
  renderFlagToPngDataUrl,
} from './flag_data.js';
import { generateRandomFlag } from './flag_generator.js';
import { WorkspaceCanvas } from './workspace.js';
import { InspectorController } from './inspector.js';
import { EmblemShelf } from './emblem_shelf.js';
import { ProjectHub } from './hub.js';
import { putSavedFlag } from './storage.js';

const MAX_UNDO_HISTORY = 50;

class VexiApp {
  constructor() {
    this.currentView = 'hub';
    this.project = this._createBlankProject();
    this.currentSavedId = null;
    this.flagName = 'Untitled Flag';
    this.selectedObject = null;
    this.isDirty = false;

    // 50-step Undo / Redo
    this.undoStack = [];
    this.redoStack = [];
    this.lastSnapshot = null;
    this._debounceTimer = null;

    // Views & UI refs
    this.hubView = document.getElementById('hub-view');
    this.editorView = document.getElementById('editor-view');
    this.editorBody = document.getElementById('editor-body');
    this.editorTitleEl = document.getElementById('editor-title');
    this.undoBtn = document.getElementById('undo-btn');
    this.redoBtn = document.getElementById('redo-btn');
    this.sidebarToggleBtn = document.getElementById('sidebar-toggle-btn');
    this.exportPopover = document.getElementById('export-popover');
    this.savePopover = document.getElementById('save-popover');
    this.fileOpenInput = document.getElementById('file-open-flag');
    this.mobileSelBar = document.getElementById('mobile-selection-bar');

    this.modalBackdrop = document.getElementById('modal-backdrop');
    this.modalTitle = document.getElementById('modal-title');
    this.modalBody = document.getElementById('modal-body');
    this.modalFooter = document.getElementById('modal-footer');
    this.toastContainer = document.getElementById('toast-container');

    this._initTheme();
    this._initSubsystems();
    this._bindHeaderAndShortcuts();
    this._bindMobileTabs();
    this._bindDragDropOpen();
    this._registerServiceWorker();
  }

  _createBlankProject() {
    return {
      ratio_x: 2,
      ratio_y: 1,
      base_color: { r: 1, g: 1, b: 1, a: 1 },
      orientation: 'horizontal',
      stripes: [],
      objects: [],
    };
  }

  _initTheme() {
    const saved = localStorage.getItem('vexi_theme');
    if (saved === 'light' || saved === 'dark') {
      document.documentElement.setAttribute('data-theme', saved);
    }
    document.getElementById('hub-theme-btn')?.addEventListener('click', () => {
      const current = document.documentElement.getAttribute('data-theme');
      const prefersDark = window.matchMedia('(prefers-color-scheme: dark)').matches;
      const isDarkNow = current ? current === 'dark' : prefersDark;
      const next = isDarkNow ? 'light' : 'dark';
      document.documentElement.setAttribute('data-theme', next);
      localStorage.setItem('vexi_theme', next);
      this.showToast(`Switched to ${next} theme`);
    });
  }

  _initSubsystems() {
    this.workspace = new WorkspaceCanvas(document.getElementById('flag-canvas'), {
      onFocus: (obj) => this.selectObject(obj, true),
      onTransform: (obj) => this.inspector.syncObjectRowFields(obj),
      onCommit: () => this.pushSnapshot(),
    });

    this.inspector = new InspectorController({
      onProjectChanged: ({ commit, debounced } = {}) => {
        this.workspace.setProject(this.project);
        this.markDirty();
        if (commit) this.pushSnapshot();
        else if (debounced) this.scheduleDebouncedSnapshot();
      },
      onAddRect: () => this.addShape('rect'),
      onAddCircle: () => this.addShape('circle'),
      onFocusObject: (obj) => this.selectObject(obj, false),
      onMoveObject: (obj, dir) => this.moveObject(obj, dir),
      onDuplicateObject: (obj) => this.duplicateObject(obj),
      onDeleteObject: (obj) => this.deleteObject(obj),
    });

    this.emblemShelf = new EmblemShelf({
      onSelectSvgText: (svgText) => this.addEmblem(svgText),
      showToast: (msg) => this.showToast(msg),
      openModal: (opts) => this.openModal(opts),
    });

    this.hub = new ProjectHub({
      onNew: () => this.openNewFlag(),
      onRandom: () => this.openRandomFlag(),
      onOpenFile: () => this.triggerOpenFlagFile(),
      onOpenSaved: (rec) => this.openSavedRecord(rec),
      showToast: (msg) => this.showToast(msg),
      openModal: (opts) => this.openModal(opts),
    });

    this.hub.init();
    this.emblemShelf.init();
  }

  _bindHeaderAndShortcuts() {
    // Sidebar toggle
    this.sidebarToggleBtn?.addEventListener('click', () => {
      const hidden = this.editorBody.classList.toggle('sidebar-hidden');
      this.sidebarToggleBtn.classList.toggle('active', !hidden);
    });

    // Projects Hub button
    document.getElementById('projects-btn')?.addEventListener('click', () => {
      this.goToHub();
    });

    // Undo / Redo
    this.undoBtn?.addEventListener('click', () => this.performUndo());
    this.redoBtn?.addEventListener('click', () => this.performRedo());

    // Random Flag
    document.getElementById('random-btn')?.addEventListener('click', () => {
      this.applyGeneratedRandomFlag();
    });

    // Rename flag by clicking header title
    document.getElementById('title-rename-btn')?.addEventListener('click', () => {
      this.promptRenameFlag();
    });

    // Popovers
    const closePopovers = () => {
      this.exportPopover.classList.add('hidden');
      this.savePopover.classList.add('hidden');
    };

    document.getElementById('export-menu-btn')?.addEventListener('click', (e) => {
      e.stopPropagation();
      const willShow = this.exportPopover.classList.contains('hidden');
      closePopovers();
      if (willShow) this.exportPopover.classList.remove('hidden');
    });

    document.getElementById('save-menu-btn')?.addEventListener('click', (e) => {
      e.stopPropagation();
      const willShow = this.savePopover.classList.contains('hidden');
      closePopovers();
      if (willShow) this.savePopover.classList.remove('hidden');
    });

    document.addEventListener('click', closePopovers);

    // Save & Save As
    document.getElementById('save-btn')?.addEventListener('click', () => this.saveCurrentProject(false));
    document.getElementById('pop-save-btn')?.addEventListener('click', () => {
      closePopovers();
      this.saveCurrentProject(false);
    });
    document.getElementById('pop-save-as-btn')?.addEventListener('click', () => {
      closePopovers();
      this.promptSaveAs();
    });
    document.getElementById('pop-open-file-btn')?.addEventListener('click', () => {
      closePopovers();
      this.triggerOpenFlagFile();
    });

    // Exports
    document.getElementById('export-svg-btn')?.addEventListener('click', () => {
      closePopovers();
      this.exportSvg();
    });
    document.getElementById('export-png-btn')?.addEventListener('click', () => {
      closePopovers();
      this.promptExportPng();
    });
    document.getElementById('export-flag-btn')?.addEventListener('click', () => {
      closePopovers();
      this.exportFlagFile();
    });

    // Open .flag file input
    this.fileOpenInput?.addEventListener('change', async () => {
      const file = this.fileOpenInput.files?.[0];
      if (!file) return;
      await this.loadFlagFileObject(file);
    });

    // Mobile floating selection bar
    document.getElementById('mob-sel-edit')?.addEventListener('click', () => {
      if (!this.selectedObject) return;
      this.setMobileTab('objects');
      this.inspector.expandAndScrollObject(this.selectedObject);
    });
    document.getElementById('mob-sel-center')?.addEventListener('click', () => {
      if (!this.selectedObject) return;
      this.selectedObject.x_perc = 50.0;
      this.selectedObject.y_perc = 50.0;
      this.inspector.syncObjectRowFields(this.selectedObject);
      this.workspace.requestDraw();
      this.pushSnapshot();
    });
    document.getElementById('mob-sel-dup')?.addEventListener('click', () => {
      if (this.selectedObject) this.duplicateObject(this.selectedObject);
    });
    document.getElementById('mob-sel-del')?.addEventListener('click', () => {
      if (this.selectedObject) this.deleteObject(this.selectedObject);
    });

    // Modal backdrop close on click outside or Escape
    this.modalBackdrop?.addEventListener('click', (e) => {
      if (e.target === this.modalBackdrop) this.closeModal();
    });

    // Global Keyboard Shortcuts (matching src/flag_maker_window.c)
    window.addEventListener('keydown', (e) => {
      if (!this.modalBackdrop.classList.contains('hidden')) {
        if (e.key === 'Escape') this.closeModal();
        return;
      }
      if (this.currentView !== 'editor') return;

      const tag = document.activeElement?.tagName;
      const typing = tag === 'INPUT' || tag === 'TEXTAREA' || document.activeElement?.isContentEditable;
      const mod = e.ctrlKey || e.metaKey;

      if (mod) {
        const k = e.key.toLowerCase();
        if (k === 's') {
          e.preventDefault();
          if (e.shiftKey) this.promptSaveAs();
          else this.saveCurrentProject(false);
          return;
        }
        if (k === 'z' && !typing) {
          e.preventDefault();
          if (e.shiftKey) this.performRedo();
          else this.performUndo();
          return;
        }
        if (k === 'y' && !typing) {
          e.preventDefault();
          this.performRedo();
          return;
        }
        if (k === 'd' && !typing && this.selectedObject) {
          e.preventDefault();
          this.duplicateObject(this.selectedObject);
          return;
        }
        return;
      }

      if (typing) return;

      if (e.key === 'Escape' && this.selectedObject) {
        e.preventDefault();
        this.selectObject(null, false);
        return;
      }

      if ((e.key === 'Delete' || e.key === 'Backspace') && this.selectedObject) {
        e.preventDefault();
        this.deleteObject(this.selectedObject);
        return;
      }

      if (this.selectedObject) {
        const step = e.shiftKey ? 5.0 : 0.5;
        let nudged = false;
        if (e.key === 'ArrowLeft') { this.selectedObject.x_perc -= step; nudged = true; }
        else if (e.key === 'ArrowRight') { this.selectedObject.x_perc += step; nudged = true; }
        else if (e.key === 'ArrowUp') { this.selectedObject.y_perc -= step; nudged = true; }
        else if (e.key === 'ArrowDown') { this.selectedObject.y_perc += step; nudged = true; }

        if (nudged) {
          e.preventDefault();
          this.selectedObject.x_perc = Math.round(this.selectedObject.x_perc * 100) / 100;
          this.selectedObject.y_perc = Math.round(this.selectedObject.y_perc * 100) / 100;
          this.inspector.syncObjectRowFields(this.selectedObject);
          this.workspace.requestDraw();
          this.markDirty();
          this.scheduleDebouncedSnapshot();
        }
      }
    });
  }

  _bindMobileTabs() {
    this.editorBody.setAttribute('data-active-tab', 'emblems');
    const tabs = Array.from(document.querySelectorAll('.mobile-tab'));
    for (const tab of tabs) {
      tab.addEventListener('click', () => {
        this.setMobileTab(tab.dataset.tab);
      });
    }
  }

  setMobileTab(tabName) {
    this.editorBody.setAttribute('data-active-tab', tabName);
    for (const tab of document.querySelectorAll('.mobile-tab')) {
      tab.classList.toggle('active', tab.dataset.tab === tabName);
    }
  }

  _bindDragDropOpen() {
    window.addEventListener('dragover', (e) => {
      e.preventDefault();
    });
    window.addEventListener('drop', async (e) => {
      e.preventDefault();
      const file = e.dataTransfer?.files?.[0];
      if (!file) return;
      if (file.name.toLowerCase().endsWith('.flag') || file.name.toLowerCase().endsWith('.json')) {
        await this.loadFlagFileObject(file);
      } else if (file.name.toLowerCase().endsWith('.svg') && this.currentView === 'editor') {
        const text = await file.text();
        if (text.includes('<svg')) {
          this.addEmblem(text);
          this.showToast(`Added "${file.name}" to canvas`);
        }
      }
    });
  }

  /* =========================================================================
   * View Navigation
   * ========================================================================= */

  showView(name) {
    this.currentView = name;
    this.hubView.classList.toggle('active', name === 'hub');
    this.editorView.classList.toggle('active', name === 'editor');
    if (name === 'editor') {
      requestAnimationFrame(() => this.workspace.draw());
    } else {
      this.hub.refresh();
    }
  }

  goToHub() {
    if (!this.isDirty) {
      this.showView('hub');
      return;
    }
    const body = document.createElement('p');
    body.style.margin = '0';
    body.textContent = `Save changes to "${this.flagName}" before returning to the Project Hub?`;
    this.openModal({
      title: 'Unsaved Changes',
      bodyEl: body,
      buttons: [
        { label: 'Cancel', className: 'btn' },
        {
          label: 'Discard',
          className: 'btn destructive',
          onClick: () => {
            this.isDirty = false;
            this.showView('hub');
          },
        },
        {
          label: 'Save',
          className: 'btn suggested-action',
          onClick: async () => {
            await this.saveCurrentProject(false);
            this.showView('hub');
          },
        },
      ],
    });
  }

  openNewFlag() {
    this.project = this._createBlankProject();
    this.currentSavedId = null;
    this.flagName = 'Untitled Flag';
    this.selectedObject = null;
    this.isDirty = false;
    this._syncEditorUI();
    this.clearUndoHistory();
    this.showView('editor');
  }

  openRandomFlag() {
    this.openNewFlag();
    this.applyGeneratedRandomFlag();
  }

  async openSavedRecord(rec) {
    try {
      this.project = flagProjectFromJson(rec.json);
      this.currentSavedId = rec.id;
      this.flagName = rec.name || 'Untitled Flag';
      this.selectedObject = null;
      this.isDirty = false;
      this._syncEditorUI();
      this.clearUndoHistory();
      this.showView('editor');
    } catch (err) {
      console.error(err);
      this.showToast('Error loading saved flag project');
    }
  }

  triggerOpenFlagFile() {
    this.fileOpenInput.value = '';
    this.fileOpenInput.click();
  }

  async loadFlagFileObject(file) {
    try {
      const text = await file.text();
      this.project = flagProjectFromJson(text);
      this.currentSavedId = null;
      this.flagName = file.name.replace(/(\.flag\.json|\.flag|\.json)$/i, '') || 'Imported Flag';
      this.selectedObject = null;
      this.isDirty = false;
      this._syncEditorUI();
      this.clearUndoHistory();
      this.showView('editor');
      this.showToast(`Loaded "${this.flagName}"`);
    } catch (err) {
      console.error(err);
      this.showToast('Invalid .flag project file');
    }
  }

  _syncEditorUI() {
    this.updateTitle();
    this.workspace.setProject(this.project);
    this.workspace.setSelectedObject(this.selectedObject);
    this.inspector.setProject(this.project, this.selectedObject);
    this._updateMobileSelBar();
  }

  updateTitle() {
    const label = `${this.isDirty ? '• ' : ''}${this.flagName}`;
    this.editorTitleEl.textContent = label;
    document.title = `${label} — Vexi`;
  }

  markDirty() {
    if (!this.isDirty) {
      this.isDirty = true;
      this.updateTitle();
    }
  }

  /* =========================================================================
   * Object Operations
   * ========================================================================= */

  selectObject(obj, scrollInspector = false) {
    this.selectedObject = obj;
    this.workspace.setSelectedObject(obj);
    this.inspector.setSelectedObject(obj, scrollInspector);
    this._updateMobileSelBar();
  }

  _updateMobileSelBar() {
    if (!this.mobileSelBar) return;
    this.mobileSelBar.classList.toggle('hidden', !this.selectedObject);
  }

  addShape(kind) {
    const obj = kind === 'circle' ? createCircleObject() : createRectObject();
    if (kind === 'circle') {
      const ratio = this.project.ratio_x / Math.max(0.01, this.project.ratio_y);
      obj.height_perc = 40.0;
      obj.width_perc = Number((40.0 / ratio).toFixed(2));
      obj.locked_ratio = obj.width_perc / obj.height_perc;
    }
    this.project.objects.push(obj);
    this.selectedObject = obj;
    this.workspace.setProject(this.project);
    this.workspace.setSelectedObject(obj);
    this.inspector.renderObjects();
    this.inspector.setSelectedObject(obj, true);
    this._updateMobileSelBar();
    this.markDirty();
    this.pushSnapshot();
  }

  addEmblem(svgText) {
    const aRatio = this.project.ratio_x / Math.max(0.01, this.project.ratio_y);
    const obj = createSvgObject(svgText, aRatio, true);
    this.project.objects.push(obj);
    this.selectedObject = obj;
    this.workspace.setProject(this.project);
    this.workspace.setSelectedObject(obj);
    this.inspector.renderObjects();
    this.inspector.setSelectedObject(obj, true);
    this._updateMobileSelBar();
    this.markDirty();
    this.pushSnapshot();
  }

  moveObject(obj, direction) {
    const idx = this.project.objects.indexOf(obj);
    if (idx < 0) return;
    const target = idx + direction;
    if (target < 0 || target >= this.project.objects.length) return;
    const [item] = this.project.objects.splice(idx, 1);
    this.project.objects.splice(target, 0, item);
    this.workspace.setProject(this.project);
    this.inspector.renderObjects();
    this.inspector.setSelectedObject(this.selectedObject, false);
    this.markDirty();
    this.pushSnapshot();
  }

  duplicateObject(obj) {
    const idx = this.project.objects.indexOf(obj);
    if (idx < 0) return;
    const copy = {
      ...obj,
      id: genObjectId(),
      color: { ...obj.color },
      x_perc: Math.min(95, Math.round((obj.x_perc + 3.0) * 100) / 100),
      y_perc: Math.min(95, Math.round((obj.y_perc + 3.0) * 100) / 100),
      _img: null,
      _imgSrcKey: '',
    };
    this.project.objects.splice(idx + 1, 0, copy);
    this.selectedObject = copy;
    this.workspace.setProject(this.project);
    this.workspace.setSelectedObject(copy);
    this.inspector.renderObjects();
    this.inspector.setSelectedObject(copy, true);
    this._updateMobileSelBar();
    this.markDirty();
    this.pushSnapshot();
  }

  deleteObject(obj) {
    const idx = this.project.objects.indexOf(obj);
    if (idx < 0) return;
    this.project.objects.splice(idx, 1);
    if (this.selectedObject === obj) {
      this.selectedObject = null;
    }
    this.workspace.setProject(this.project);
    this.workspace.setSelectedObject(this.selectedObject);
    this.inspector.renderObjects();
    this._updateMobileSelBar();
    this.markDirty();
    this.pushSnapshot();
  }

  applyGeneratedRandomFlag() {
    const gen = generateRandomFlag();
    this.project = {
      ratio_x: gen.ratio_x,
      ratio_y: gen.ratio_y,
      base_color: gen.base_color,
      orientation: gen.orientation,
      stripes: gen.stripes,
      objects: gen.objects,
    };
    this.selectedObject = null;
    this._syncEditorUI();
    this.markDirty();
    this.pushSnapshot();
    this.showToast(`Generated: ${gen.style_name}`);
  }

  /* =========================================================================
   * 50-Step Undo / Redo
   * ========================================================================= */

  clearUndoHistory() {
    clearTimeout(this._debounceTimer);
    this.undoStack = [];
    this.redoStack = [];
    this.lastSnapshot = flagProjectToJson(this.project);
    this._updateUndoRedoBtns();
  }

  pushSnapshot() {
    clearTimeout(this._debounceTimer);
    const snap = flagProjectToJson(this.project);
    if (snap === this.lastSnapshot) return;
    if (this.lastSnapshot !== null) {
      this.undoStack.push(this.lastSnapshot);
      if (this.undoStack.length > MAX_UNDO_HISTORY) {
        this.undoStack.shift();
      }
    }
    this.lastSnapshot = snap;
    this.redoStack = [];
    this._updateUndoRedoBtns();
  }

  scheduleDebouncedSnapshot() {
    clearTimeout(this._debounceTimer);
    this._debounceTimer = setTimeout(() => this.pushSnapshot(), 380);
  }

  performUndo() {
    if (this.undoStack.length === 0) return;
    const prev = this.undoStack.pop();
    if (this.lastSnapshot !== null) this.redoStack.push(this.lastSnapshot);
    this.lastSnapshot = prev;
    this.project = flagProjectFromJson(prev);
    this.selectedObject = null;
    this._syncEditorUI();
    this.markDirty();
    this._updateUndoRedoBtns();
  }

  performRedo() {
    if (this.redoStack.length === 0) return;
    const next = this.redoStack.pop();
    if (this.lastSnapshot !== null) this.undoStack.push(this.lastSnapshot);
    this.lastSnapshot = next;
    this.project = flagProjectFromJson(next);
    this.selectedObject = null;
    this._syncEditorUI();
    this.markDirty();
    this._updateUndoRedoBtns();
  }

  _updateUndoRedoBtns() {
    if (this.undoBtn) this.undoBtn.disabled = this.undoStack.length === 0;
    if (this.redoBtn) this.redoBtn.disabled = this.redoStack.length === 0;
  }

  /* =========================================================================
   * Save, Rename & Export
   * ========================================================================= */

  async saveCurrentProject(forceNew = false) {
    if (!this.currentSavedId && this.flagName === 'Untitled Flag') {
      this.promptSaveAs();
      return;
    }
    const id = (!forceNew && this.currentSavedId) ? this.currentSavedId : `flag_${Date.now()}_${Math.random().toString(36).slice(2, 6)}`;
    const json = flagProjectToJson(this.project);
    const previewDataUrl = await renderFlagToPngDataUrl(this.project, 360);

    await putSavedFlag({
      id,
      name: this.flagName,
      json,
      previewDataUrl,
      updatedAt: Date.now(),
    });

    this.currentSavedId = id;
    this.isDirty = false;
    this.updateTitle();
    this.showToast(`Saved "${this.flagName}"`);
  }

  promptSaveAs() {
    const body = document.createElement('div');
    const suggested = this.flagName === 'Untitled Flag' ? '' : this.flagName;
    body.innerHTML = `
      <div class="modal-field">
        <label for="save-as-name">Flag Project Name</label>
        <input id="save-as-name" type="text" placeholder="e.g. Maritime Republic" value="${suggested.replace(/"/g, '&quot;')}" />
      </div>
    `;
    const input = body.querySelector('#save-as-name');

    const doSave = async () => {
      const name = input.value.trim() || 'Untitled Flag';
      this.flagName = name;
      await this.saveCurrentProject(true);
    };

    input.addEventListener('keydown', (e) => {
      if (e.key === 'Enter') {
        e.preventDefault();
        this.closeModal();
        doSave();
      }
    });

    this.openModal({
      title: 'Save Flag Project',
      bodyEl: body,
      focusEl: input,
      buttons: [
        { label: 'Cancel', className: 'btn' },
        { label: 'Save', className: 'btn suggested-action', onClick: doSave },
      ],
    });
  }

  promptRenameFlag() {
    const body = document.createElement('div');
    body.innerHTML = `
      <div class="modal-field">
        <label for="rename-input">Flag Name</label>
        <input id="rename-input" type="text" value="${this.flagName.replace(/"/g, '&quot;')}" />
      </div>
    `;
    const input = body.querySelector('#rename-input');

    const doRename = async () => {
      const name = input.value.trim();
      if (!name) return;
      this.flagName = name;
      this.updateTitle();
      if (this.currentSavedId) {
        await this.saveCurrentProject(false);
      } else {
        this.markDirty();
      }
    };

    input.addEventListener('keydown', (e) => {
      if (e.key === 'Enter') {
        e.preventDefault();
        this.closeModal();
        doRename();
      }
    });

    this.openModal({
      title: 'Rename Flag',
      bodyEl: body,
      focusEl: input,
      buttons: [
        { label: 'Cancel', className: 'btn' },
        { label: 'Rename', className: 'btn suggested-action', onClick: doRename },
      ],
    });
  }

  _downloadBlob(blob, filename) {
    const url = URL.createObjectURL(blob);
    const a = document.createElement('a');
    a.href = url;
    a.download = filename;
    document.body.appendChild(a);
    a.click();
    a.remove();
    setTimeout(() => URL.revokeObjectURL(url), 4000);
  }

  _safeFilename(ext) {
    const clean = (this.flagName || 'vexi-flag').replace(/[^a-zA-Z0-9 _-]+/g, '_').trim() || 'vexi-flag';
    return `${clean}.${ext}`;
  }

  exportSvg() {
    const svgStr = exportFlagToSvgString(this.project);
    const blob = new Blob([svgStr], { type: 'image/svg+xml;charset=utf-8' });
    this._downloadBlob(blob, this._safeFilename('svg'));
    this.showToast(`Exported ${this._safeFilename('svg')}`);
  }

  exportFlagFile() {
    const json = flagProjectToJson(this.project);
    // Use application/octet-stream so iOS Safari preserves the exact .flag extension
    // instead of automatically appending .json (creating .flag.json)
    const blob = new Blob([json], { type: 'application/octet-stream' });
    this._downloadBlob(blob, this._safeFilename('flag'));
    this.showToast(`Exported ${this._safeFilename('flag')}`);
  }

  promptExportPng() {
    const { flagW, flagH } = computeFlagDimensions(this.project.ratio_x, this.project.ratio_y);
    const aspect = flagW / flagH;
    const defaultW = 2400;
    const defaultH = Math.round(defaultW / aspect);

    const body = document.createElement('div');
    body.innerHTML = `
      <div class="inline-btn-row" style="flex-wrap:wrap">
        <button type="button" class="btn png-preset" data-w="1200">1200px</button>
        <button type="button" class="btn png-preset" data-w="2400">2400px</button>
        <button type="button" class="btn png-preset" data-w="4000">4000px</button>
      </div>
      <div class="modal-field">
        <label for="png-w">Width (px)</label>
        <input id="png-w" type="number" min="64" max="8192" value="${defaultW}" />
      </div>
      <div class="modal-field">
        <label for="png-h">Height (px — locked to flag ratio)</label>
        <input id="png-h" type="number" min="64" max="8192" value="${defaultH}" />
      </div>
    `;
    const wInp = body.querySelector('#png-w');
    const hInp = body.querySelector('#png-h');

    wInp.addEventListener('input', () => {
      const w = parseInt(wInp.value, 10);
      if (w > 0) hInp.value = Math.max(1, Math.round(w / aspect));
    });
    hInp.addEventListener('input', () => {
      const h = parseInt(hInp.value, 10);
      if (h > 0) wInp.value = Math.max(1, Math.round(h * aspect));
    });
    for (const pb of body.querySelectorAll('.png-preset')) {
      pb.addEventListener('click', () => {
        const w = parseInt(pb.dataset.w, 10);
        wInp.value = w;
        hInp.value = Math.max(1, Math.round(w / aspect));
      });
    }

    this.openModal({
      title: 'Export PNG Image',
      bodyEl: body,
      buttons: [
        { label: 'Cancel', className: 'btn' },
        {
          label: 'Export PNG',
          className: 'btn suggested-action',
          onClick: async () => {
            const w = Math.max(64, Math.min(8192, parseInt(wInp.value, 10) || defaultW));
            const blob = await exportFlagToPngBlob(this.project, w);
            if (blob) {
              this._downloadBlob(blob, this._safeFilename('png'));
              this.showToast(`Exported PNG (${w}×${Math.round(w / aspect)})`);
            }
          },
        },
      ],
    });
  }

  /* =========================================================================
   * Modal & Toast Utilities
   * ========================================================================= */

  openModal({ title, bodyEl, buttons = [], focusEl = null }) {
    this.modalTitle.textContent = title;
    this.modalBody.innerHTML = '';
    if (bodyEl) this.modalBody.appendChild(bodyEl);
    this.modalFooter.innerHTML = '';

    for (const cfg of buttons) {
      const btn = document.createElement('button');
      btn.type = 'button';
      btn.className = cfg.className || 'btn';
      btn.textContent = cfg.label;
      btn.addEventListener('click', async () => {
        this.closeModal();
        if (cfg.onClick) await cfg.onClick();
      });
      this.modalFooter.appendChild(btn);
    }

    this.modalBackdrop.classList.remove('hidden');
    if (focusEl) {
      setTimeout(() => {
        focusEl.focus();
        if (focusEl.select) focusEl.select();
      }, 30);
    }
  }

  closeModal() {
    this.modalBackdrop.classList.add('hidden');
  }

  showToast(message) {
    const el = document.createElement('div');
    el.className = 'toast';
    el.textContent = message;
    this.toastContainer.appendChild(el);
    setTimeout(() => {
      el.style.transition = 'opacity 0.25s ease';
      el.style.opacity = '0';
      setTimeout(() => el.remove(), 260);
    }, 2800);
  }

  _registerServiceWorker() {
    if ('serviceWorker' in navigator && (location.protocol === 'https:' || location.hostname === 'localhost' || location.hostname === '127.0.0.1')) {
      navigator.serviceWorker.register('./sw.js').catch(() => {});
    }
  }
}

window.addEventListener('DOMContentLoaded', () => {
  window.__vexiApp = new VexiApp();
});
