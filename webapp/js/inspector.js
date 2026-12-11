// Inspector Sidebar Controller (Flag Properties, Stripes, and Expandable Object Rows 1:1)

import {
  extractSvgColorGroups,
  parseHexColor,
  recolorSvgGroup,
  rgbaToHex,
  tagSvgColors,
  COLOR_CLUSTER_THRESHOLD,
} from './color_utils.js';
import { normalizeSvgForImage, setObjectSvgText } from './flag_data.js';

function fmt4g(n) {
  return Number.isFinite(n) ? String(Number(n.toPrecision(4))) : '0';
}

export class InspectorController {
  constructor(callbacks = {}) {
    this.callbacks = callbacks;
    this.project = null;
    this.selectedObject = null;
    this.expandedIds = new Set();
    this._rowRefs = new Map();
    this._blocking = false;

    this.presetBtns = Array.from(document.querySelectorAll('.preset-btn'));
    this.ratioXInput = document.getElementById('ratio-x-input');
    this.ratioYInput = document.getElementById('ratio-y-input');
    this.baseColorInput = document.getElementById('base-color-input');
    this.baseColorSwatch = document.getElementById('base-color-swatch');

    this.addStripeBtn = document.getElementById('add-stripe-btn');
    this.stripesListEl = document.getElementById('stripes-list');
    this.oriBtns = Array.from(document.querySelectorAll('.ori-btn'));

    this.addRectBtn = document.getElementById('add-rect-btn');
    this.addCircleBtn = document.getElementById('add-circle-btn');
    this.objectsListEl = document.getElementById('objects-list');

    this._bindStaticControls();
  }

  _bindStaticControls() {
    for (const btn of this.presetBtns) {
      btn.addEventListener('click', () => {
        if (!this.project) return;
        this.project.ratio_x = parseFloat(btn.dataset.rx);
        this.project.ratio_y = parseFloat(btn.dataset.ry);
        this.syncProperties();
        this.callbacks.onProjectChanged?.({ commit: true });
      });
    }

    const onRatioInput = () => {
      if (this._blocking || !this.project) return;
      const rx = parseFloat(this.ratioXInput.value);
      const ry = parseFloat(this.ratioYInput.value);
      if (Number.isFinite(rx) && rx > 0) this.project.ratio_x = rx;
      if (Number.isFinite(ry) && ry > 0) this.project.ratio_y = ry;
      this._updatePresetHighlights();
      this.callbacks.onProjectChanged?.({ debounced: true });
    };
    this.ratioXInput.addEventListener('input', onRatioInput);
    this.ratioYInput.addEventListener('input', onRatioInput);

    this.baseColorInput.addEventListener('input', () => {
      if (!this.project) return;
      const rgba = parseHexColor(this.baseColorInput.value);
      if (rgba) {
        this.project.base_color = rgba;
        this.baseColorSwatch.style.background = this.baseColorInput.value;
        this.callbacks.onProjectChanged?.({ debounced: true });
      }
    });
    this.baseColorInput.addEventListener('change', () => {
      this.callbacks.onProjectChanged?.({ commit: true });
    });

    this.addStripeBtn.addEventListener('click', () => {
      if (!this.project) return;
      const defaults = [
        { r: 0.08, g: 0.24, b: 0.56, a: 1 },
        { r: 0.96, g: 0.97, b: 0.99, a: 1 },
        { r: 0.78, g: 0.12, b: 0.16, a: 1 },
        { r: 0.95, g: 0.76, b: 0.18, a: 1 },
        { r: 0.06, g: 0.45, b: 0.25, a: 1 },
      ];
      const pick = defaults[this.project.stripes.length % defaults.length];
      this.project.stripes.push({ ...pick });
      this.renderStripes();
      this.callbacks.onProjectChanged?.({ commit: true });
    });

    for (const btn of this.oriBtns) {
      btn.addEventListener('click', () => {
        if (!this.project) return;
        this.project.orientation = btn.dataset.ori;
        this._updateOrientationHighlights();
        this.callbacks.onProjectChanged?.({ commit: true });
      });
    }

    this.addRectBtn.addEventListener('click', () => this.callbacks.onAddRect?.());
    this.addCircleBtn.addEventListener('click', () => this.callbacks.onAddCircle?.());
  }

  setProject(project, selectedObject = null) {
    this.project = project;
    this.selectedObject = selectedObject;
    this.syncProperties();
    this.renderStripes();
    this.renderObjects();
  }

  setSelectedObject(obj, scrollIntoView = false) {
    this.selectedObject = obj;
    for (const [id, refs] of this._rowRefs.entries()) {
      const isSel = Boolean(obj && obj.id === id);
      refs.rowEl.classList.toggle('selected', isSel);
      if (isSel && scrollIntoView) {
        refs.rowEl.scrollIntoView({ behavior: 'smooth', block: 'nearest' });
      }
    }
  }

  expandAndScrollObject(obj) {
    if (!obj) return;
    this.expandedIds.add(obj.id);
    const refs = this._rowRefs.get(obj.id);
    if (refs) {
      refs.rowEl.classList.add('expanded');
      refs.rowEl.scrollIntoView({ behavior: 'smooth', block: 'nearest' });
    }
  }

  syncProperties() {
    if (!this.project) return;
    this._blocking = true;
    this.ratioXInput.value = fmt4g(this.project.ratio_x);
    this.ratioYInput.value = fmt4g(this.project.ratio_y);
    const baseHex = rgbaToHex(this.project.base_color, false);
    this.baseColorInput.value = baseHex;
    this.baseColorSwatch.style.background = baseHex;
    this._updatePresetHighlights();
    this._updateOrientationHighlights();
    this._blocking = false;
  }

  _updatePresetHighlights() {
    if (!this.project) return;
    for (const btn of this.presetBtns) {
      const match =
        Math.abs(this.project.ratio_x - parseFloat(btn.dataset.rx)) < 0.01 &&
        Math.abs(this.project.ratio_y - parseFloat(btn.dataset.ry)) < 0.01;
      btn.classList.toggle('active', match);
    }
  }

  _updateOrientationHighlights() {
    if (!this.project) return;
    for (const btn of this.oriBtns) {
      btn.classList.toggle('active', btn.dataset.ori === this.project.orientation);
    }
  }

  renderStripes() {
    if (!this.project) return;
    this.stripesListEl.innerHTML = '';

    if (this.project.stripes.length === 0) {
      const empty = document.createElement('span');
      empty.className = 'dim-label';
      empty.style.fontSize = '12.5px';
      empty.textContent = 'None (uses Base Color)';
      this.stripesListEl.appendChild(empty);
      return;
    }

    this.project.stripes.forEach((col, idx) => {
      const chip = document.createElement('div');
      chip.className = 'stripe-chip';

      const hex = rgbaToHex(col, false);
      const wrap = document.createElement('label');
      wrap.className = 'color-swatch-wrap';
      wrap.title = `Stripe ${idx + 1} (${hex})`;

      const inp = document.createElement('input');
      inp.type = 'color';
      inp.value = hex;
      const swatch = document.createElement('span');
      swatch.className = 'color-swatch';
      swatch.style.background = hex;

      inp.addEventListener('input', () => {
        const rgba = parseHexColor(inp.value);
        if (rgba) {
          this.project.stripes[idx] = rgba;
          swatch.style.background = inp.value;
          wrap.title = `Stripe ${idx + 1} (${inp.value})`;
          this.callbacks.onProjectChanged?.({ debounced: true });
        }
      });
      inp.addEventListener('change', () => {
        this.callbacks.onProjectChanged?.({ commit: true });
      });

      wrap.appendChild(inp);
      wrap.appendChild(swatch);
      chip.appendChild(wrap);

      const delBtn = document.createElement('button');
      delBtn.type = 'button';
      delBtn.className = 'icon-btn flat stripe-del-btn';
      delBtn.title = 'Remove Stripe';
      delBtn.innerHTML = `<svg width="14" height="14" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><polyline points="3 6 5 6 21 6"/><path d="M19 6l-1 14a2 2 0 0 1-2 2H8a2 2 0 0 1-2-2L5 6"/><path d="M10 11v6M14 11v6"/></svg>`;
      delBtn.addEventListener('click', () => {
        this.project.stripes.splice(idx, 1);
        this.renderStripes();
        this.callbacks.onProjectChanged?.({ commit: true });
      });
      chip.appendChild(delBtn);

      this.stripesListEl.appendChild(chip);
    });
  }

  renderObjects() {
    if (!this.project) return;
    this.objectsListEl.innerHTML = '';
    this._rowRefs.clear();

    const objs = this.project.objects || [];
    if (objs.length === 0) {
      const emptyRow = document.createElement('div');
      emptyRow.className = 'action-row';
      emptyRow.innerHTML = `<span class="dim-label" style="font-size:13px">No objects yet — pick an emblem or add a shape.</span>`;
      this.objectsListEl.appendChild(emptyRow);
      return;
    }

    objs.forEach((obj, idx) => {
      const rowEl = this._buildObjectRow(obj, idx, objs.length);
      this.objectsListEl.appendChild(rowEl);
    });
  }

  syncObjectRowFields(obj) {
    if (!obj) return;
    const refs = this._rowRefs.get(obj.id);
    if (!refs) return;
    this._blocking = true;
    refs.wInput.value = fmt4g(obj.width_perc);
    refs.hInput.value = fmt4g(obj.height_perc);
    refs.xInput.value = fmt4g(obj.x_perc);
    refs.yInput.value = fmt4g(obj.y_perc);
    refs.rotInput.value = fmt4g(obj.rot_radians * 180.0 / Math.PI);
    if (refs.flipH) refs.flipH.checked = Boolean(obj.hflip);
    if (refs.flipV) refs.flipV.checked = Boolean(obj.vflip);
    this._updatePreviewTile(refs.previewTile, obj);
    this._blocking = false;
  }

  _updatePreviewTile(tile, obj) {
    tile.innerHTML = '';
    if (obj.type === 'rect') {
      const box = document.createElement('div');
      box.style.width = '22px';
      box.style.height = '22px';
      box.style.borderRadius = '4px';
      box.style.background = rgbaToHex(obj.color, false);
      box.style.border = '1px solid rgba(0,0,0,0.28)';
      tile.appendChild(box);
    } else if (obj.type === 'circle') {
      const dot = document.createElement('div');
      dot.style.width = '22px';
      dot.style.height = '22px';
      dot.style.borderRadius = '50%';
      dot.style.background = rgbaToHex(obj.color, false);
      dot.style.border = '1px solid rgba(0,0,0,0.28)';
      tile.appendChild(dot);
    } else if (obj.type === 'svg' && obj.svg_text) {
      const img = document.createElement('img');
      img.src = `data:image/svg+xml;charset=utf-8,${encodeURIComponent(normalizeSvgForImage(obj.svg_text))}`;
      img.style.transform = `scale(${obj.hflip ? -1 : 1}, ${obj.vflip ? -1 : 1})`;
      tile.appendChild(img);
    }
  }

  _buildObjectRow(obj, idx, total) {
    const isSelected = Boolean(this.selectedObject && this.selectedObject.id === obj.id);
    const isExpanded = this.expandedIds.has(obj.id);

    const rowEl = document.createElement('div');
    rowEl.className = `object-row${isSelected ? ' selected' : ''}${isExpanded ? ' expanded' : ''}`;

    // Header
    const header = document.createElement('div');
    header.className = 'object-row-header';

    const prefix = document.createElement('div');
    prefix.className = 'object-row-prefix';

    const previewTile = document.createElement('div');
    previewTile.className = 'obj-preview-tile';
    this._updatePreviewTile(previewTile, obj);
    prefix.appendChild(previewTile);

    const colorsGrid = document.createElement('div');
    colorsGrid.className = 'obj-colors-grid';

    if (obj.type === 'rect' || obj.type === 'circle') {
      const hex = rgbaToHex(obj.color, false);
      const wrap = document.createElement('label');
      wrap.className = 'color-swatch-wrap';
      wrap.title = hex;
      const inp = document.createElement('input');
      inp.type = 'color';
      inp.value = hex;
      const sw = document.createElement('span');
      sw.className = 'color-swatch';
      sw.style.background = hex;
      inp.addEventListener('click', (e) => e.stopPropagation());
      inp.addEventListener('input', () => {
        const rgba = parseHexColor(inp.value);
        if (rgba) {
          obj.color = rgba;
          sw.style.background = inp.value;
          this._updatePreviewTile(previewTile, obj);
          this.callbacks.onProjectChanged?.({ debounced: true });
        }
      });
      inp.addEventListener('change', () => this.callbacks.onProjectChanged?.({ commit: true }));
      wrap.appendChild(inp);
      wrap.appendChild(sw);
      colorsGrid.appendChild(wrap);

      const title = document.createElement('span');
      title.className = 'obj-title';
      title.textContent = obj.type === 'rect' ? 'Rectangle' : 'Circle';
      prefix.appendChild(colorsGrid);
      prefix.appendChild(title);
    } else if (obj.type === 'svg') {
      // Ensure SVG has color-group tags
      if (obj.svg_text && !obj.svg_text.includes('data-cg-') && !obj.svg_text.includes('/*cg')) {
        setObjectSvgText(obj, tagSvgColors(obj.svg_text, COLOR_CLUSTER_THRESHOLD));
      }
      const groups = extractSvgColorGroups(obj.svg_text);
      for (const grp of groups) {
        const hex = rgbaToHex(grp.rgba, false);
        const wrap = document.createElement('label');
        wrap.className = 'color-swatch-wrap';
        wrap.title = `${grp.category} (${hex})`;
        const inp = document.createElement('input');
        inp.type = 'color';
        inp.value = hex;
        const sw = document.createElement('span');
        sw.className = 'color-swatch';
        sw.style.background = hex;
        inp.addEventListener('click', (e) => e.stopPropagation());
        inp.addEventListener('input', () => {
          const rgba = parseHexColor(inp.value);
          if (rgba) {
            const updated = recolorSvgGroup(obj.svg_text, grp.groupId, rgba);
            setObjectSvgText(obj, updated);
            sw.style.background = inp.value;
            wrap.title = `${grp.category} (${inp.value})`;
            this._updatePreviewTile(previewTile, obj);
            this.callbacks.onProjectChanged?.({ debounced: true });
          }
        });
        inp.addEventListener('change', () => this.callbacks.onProjectChanged?.({ commit: true }));
        wrap.appendChild(inp);
        wrap.appendChild(sw);
        colorsGrid.appendChild(wrap);
      }
      prefix.appendChild(colorsGrid);
    }

    header.appendChild(prefix);

    // Suffix buttons: Up, Down, Duplicate, Delete + Expand chevron
    const suffix = document.createElement('div');
    suffix.className = 'object-row-suffix';

    const linked = document.createElement('div');
    linked.className = 'linked-group';

    const makeSmallBtn = (title, svgHtml, disabled, onClick) => {
      const b = document.createElement('button');
      b.type = 'button';
      b.className = 'icon-btn';
      b.title = title;
      b.disabled = disabled;
      b.innerHTML = svgHtml;
      b.addEventListener('click', (e) => {
        e.stopPropagation();
        onClick();
      });
      return b;
    };

    linked.appendChild(makeSmallBtn(
      'Move Layer Up',
      `<svg width="14" height="14" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.2" stroke-linecap="round" stroke-linejoin="round"><polyline points="18 15 12 9 6 15"/></svg>`,
      idx === 0,
      () => this.callbacks.onMoveObject?.(obj, -1)
    ));
    linked.appendChild(makeSmallBtn(
      'Move Layer Down',
      `<svg width="14" height="14" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.2" stroke-linecap="round" stroke-linejoin="round"><polyline points="6 9 12 15 18 9"/></svg>`,
      idx === total - 1,
      () => this.callbacks.onMoveObject?.(obj, 1)
    ));
    linked.appendChild(makeSmallBtn(
      'Duplicate Object (Ctrl+D)',
      `<svg width="14" height="14" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><rect x="9" y="9" width="13" height="13" rx="2"/><path d="M5 15H4a2 2 0 0 1-2-2V4a2 2 0 0 1 2-2h9a2 2 0 0 1 2 2v1"/></svg>`,
      false,
      () => this.callbacks.onDuplicateObject?.(obj)
    ));
    linked.appendChild(makeSmallBtn(
      'Delete Object',
      `<svg width="14" height="14" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><polyline points="3 6 5 6 21 6"/><path d="M19 6l-1 14a2 2 0 0 1-2 2H8a2 2 0 0 1-2-2L5 6"/></svg>`,
      false,
      () => this.callbacks.onDeleteObject?.(obj)
    ));

    suffix.appendChild(linked);

    const expandBtn = document.createElement('button');
    expandBtn.type = 'button';
    expandBtn.className = 'icon-btn flat obj-expand-btn';
    expandBtn.title = 'Expand Transform Controls';
    expandBtn.innerHTML = `<svg width="14" height="14" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.2" stroke-linecap="round" stroke-linejoin="round"><polyline points="6 9 12 15 18 9"/></svg>`;
    const toggleExpand = () => {
      if (this.expandedIds.has(obj.id)) {
        this.expandedIds.delete(obj.id);
        rowEl.classList.remove('expanded');
      } else {
        this.expandedIds.add(obj.id);
        rowEl.classList.add('expanded');
      }
    };
    expandBtn.addEventListener('click', (e) => {
      e.stopPropagation();
      toggleExpand();
      this.callbacks.onFocusObject?.(obj);
    });
    suffix.appendChild(expandBtn);
    header.appendChild(suffix);

    header.addEventListener('click', () => {
      this.callbacks.onFocusObject?.(obj);
      toggleExpand();
    });

    rowEl.appendChild(header);

    // Body (expanded transform controls)
    const body = document.createElement('div');
    body.className = 'object-row-body';

    const makeEntry = (label, val) => {
      const lbl = document.createElement('label');
      lbl.className = 'entry-row';
      lbl.innerHTML = `<span class="entry-label">${label}</span>`;
      const inp = document.createElement('input');
      inp.type = 'number';
      inp.step = 'any';
      inp.inputMode = 'decimal';
      inp.value = val;
      lbl.appendChild(inp);
      return { lbl, inp };
    };

    // Width & Height grid
    const whGrid = document.createElement('div');
    whGrid.className = 'obj-fields-grid';
    const wField = makeEntry('Width %', fmt4g(obj.width_perc));
    const hField = makeEntry('Height %', fmt4g(obj.height_perc));
    whGrid.appendChild(wField.lbl);
    whGrid.appendChild(hField.lbl);
    body.appendChild(whGrid);

    // Lock size row
    const lockRow = document.createElement('div');
    lockRow.className = 'action-row';
    lockRow.innerHTML = `<span class="row-title">Size %</span>`;
    const lockLabel = document.createElement('label');
    lockLabel.className = 'check-label';
    const lockCheck = document.createElement('input');
    lockCheck.type = 'checkbox';
    lockCheck.checked = Boolean(obj.locked_aspect);
    lockLabel.appendChild(lockCheck);
    lockLabel.appendChild(document.createTextNode('Lock Size'));
    lockRow.appendChild(lockLabel);
    body.appendChild(lockRow);

    // Center X & Y grid
    const xyGrid = document.createElement('div');
    xyGrid.className = 'obj-fields-grid';
    const xField = makeEntry('Center X %', fmt4g(obj.x_perc));
    const yField = makeEntry('Center Y %', fmt4g(obj.y_perc));
    xyGrid.appendChild(xField.lbl);
    xyGrid.appendChild(yField.lbl);
    body.appendChild(xyGrid);

    // Align buttons row
    const alignRow = document.createElement('div');
    alignRow.className = 'action-row';
    alignRow.innerHTML = `<span class="row-title">Align</span>`;
    const alignBtns = document.createElement('div');
    alignBtns.className = 'inline-btn-row';
    const cHBtn = document.createElement('button');
    cHBtn.type = 'button';
    cHBtn.className = 'btn';
    cHBtn.textContent = 'Center H';
    cHBtn.addEventListener('click', () => {
      obj.x_perc = 50.0;
      this.syncObjectRowFields(obj);
      this.callbacks.onProjectChanged?.({ commit: true });
    });
    const cVBtn = document.createElement('button');
    cVBtn.type = 'button';
    cVBtn.className = 'btn';
    cVBtn.textContent = 'Center V';
    cVBtn.addEventListener('click', () => {
      obj.y_perc = 50.0;
      this.syncObjectRowFields(obj);
      this.callbacks.onProjectChanged?.({ commit: true });
    });
    alignBtns.appendChild(cHBtn);
    alignBtns.appendChild(cVBtn);
    alignRow.appendChild(alignBtns);
    body.appendChild(alignRow);

    // Rotation
    const rotField = makeEntry('Rotate (deg)', fmt4g(obj.rot_radians * 180.0 / Math.PI));
    body.appendChild(rotField.lbl);

    // Flip (for SVG only)
    let flipH = null;
    let flipV = null;
    if (obj.type === 'svg') {
      const flipRow = document.createElement('div');
      flipRow.className = 'action-row';
      flipRow.innerHTML = `<span class="row-title">Flip</span>`;
      const flipBox = document.createElement('div');
      flipBox.className = 'inline-btn-row';
      flipBox.style.gap = '12px';

      const fhLbl = document.createElement('label');
      fhLbl.className = 'check-label';
      flipH = document.createElement('input');
      flipH.type = 'checkbox';
      flipH.checked = Boolean(obj.hflip);
      fhLbl.appendChild(flipH);
      fhLbl.appendChild(document.createTextNode('Horizontal'));

      const fvLbl = document.createElement('label');
      fvLbl.className = 'check-label';
      flipV = document.createElement('input');
      flipV.type = 'checkbox';
      flipV.checked = Boolean(obj.vflip);
      fvLbl.appendChild(flipV);
      fvLbl.appendChild(document.createTextNode('Vertical'));

      flipH.addEventListener('change', () => {
        obj.hflip = flipH.checked;
        this._updatePreviewTile(previewTile, obj);
        this.callbacks.onProjectChanged?.({ commit: true });
      });
      flipV.addEventListener('change', () => {
        obj.vflip = flipV.checked;
        this._updatePreviewTile(previewTile, obj);
        this.callbacks.onProjectChanged?.({ commit: true });
      });

      flipBox.appendChild(fhLbl);
      flipBox.appendChild(fvLbl);
      flipRow.appendChild(flipBox);
      body.appendChild(flipRow);
    }

    // Bind numeric change handlers
    lockCheck.addEventListener('change', () => {
      obj.locked_aspect = lockCheck.checked;
      if (obj.locked_aspect && obj.height_perc > 0) {
        obj.locked_ratio = obj.width_perc / obj.height_perc;
      }
    });

    const onNumeric = (source) => {
      if (this._blocking) return;
      const wv = parseFloat(wField.inp.value);
      const hv = parseFloat(hField.inp.value);
      const xv = parseFloat(xField.inp.value);
      const yv = parseFloat(yField.inp.value);
      const rv = parseFloat(rotField.inp.value);

      if (Number.isFinite(wv)) obj.width_perc = Math.max(0.1, wv);
      if (Number.isFinite(hv)) obj.height_perc = Math.max(0.1, hv);
      if (Number.isFinite(xv)) obj.x_perc = xv;
      if (Number.isFinite(yv)) obj.y_perc = yv;
      if (Number.isFinite(rv)) obj.rot_radians = rv * Math.PI / 180.0;

      if (obj.locked_aspect && obj.locked_ratio > 0) {
        this._blocking = true;
        if (source === 'w') {
          obj.height_perc = Math.max(0.1, Math.round((obj.width_perc / obj.locked_ratio) * 100) / 100);
          hField.inp.value = fmt4g(obj.height_perc);
        } else if (source === 'h') {
          obj.width_perc = Math.max(0.1, Math.round((obj.height_perc * obj.locked_ratio) * 100) / 100);
          wField.inp.value = fmt4g(obj.width_perc);
        }
        this._blocking = false;
      } else if (!obj.locked_aspect && obj.height_perc > 0) {
        obj.locked_ratio = obj.width_perc / obj.height_perc;
      }

      this.callbacks.onProjectChanged?.({ debounced: true });
    };

    wField.inp.addEventListener('input', () => onNumeric('w'));
    hField.inp.addEventListener('input', () => onNumeric('h'));
    xField.inp.addEventListener('input', () => onNumeric('x'));
    yField.inp.addEventListener('input', () => onNumeric('y'));
    rotField.inp.addEventListener('input', () => onNumeric('r'));

    rowEl.appendChild(body);

    this._rowRefs.set(obj.id, {
      rowEl,
      previewTile,
      wInput: wField.inp,
      hInput: hField.inp,
      xInput: xField.inp,
      yInput: yField.inp,
      rotInput: rotField.inp,
      flipH,
      flipV,
    });

    return rowEl;
  }
}
