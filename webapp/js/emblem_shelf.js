// Fast Emblem Library Shelf (1,410 built-in PD/CC0 emblems + custom SVG importer + favorites)

import { tagSvgColors, COLOR_CLUSTER_THRESHOLD } from './color_utils.js';
import { normalizeSvgForImage } from './flag_data.js';
import {
  resolveAssetBase,
  listCustomEmblems,
  putCustomEmblem,
  deleteCustomEmblem,
  loadFavorites,
  saveFavorites,
} from './storage.js';

const BATCH_SIZE = 120;

export class EmblemShelf {
  constructor(callbacks = {}) {
    this.callbacks = callbacks; // { onSelectSvgText, showToast, openModal }
    this.assetBase = './';
    this.allItems = [];
    this.filteredItems = [];
    this.renderedCount = 0;
    this.favorites = new Set();
    this.searchQuery = '';
    this.favsOnly = false;
    this._svgTextCache = new Map();

    this.shelfEl = document.getElementById('emblem-shelf');
    this.collapseBtn = document.getElementById('shelf-collapse-btn');
    this.favSwitch = document.getElementById('emblem-fav-switch');
    this.searchInput = document.getElementById('emblem-search-input');
    this.countLabel = document.getElementById('emblem-count-label');
    this.importBtn = document.getElementById('import-svg-btn');
    this.scrollEl = document.getElementById('emblem-grid-scroll');
    this.gridEl = document.getElementById('emblem-grid');
    this.fileInput = document.getElementById('file-import-svg');

    this._bindEvents();
  }

  _bindEvents() {
    this.collapseBtn?.addEventListener('click', () => {
      this.shelfEl.classList.toggle('collapsed');
    });

    this.favSwitch?.addEventListener('change', () => {
      this.favsOnly = this.favSwitch.checked;
      this.applyFilter();
    });

    let searchTimer = null;
    this.searchInput?.addEventListener('input', () => {
      clearTimeout(searchTimer);
      searchTimer = setTimeout(() => {
        this.searchQuery = this.searchInput.value.trim().toLowerCase();
        this.applyFilter();
      }, 90);
    });

    this.scrollEl?.addEventListener('scroll', () => {
      if (this.renderedCount >= this.filteredItems.length) return;
      const { scrollTop, clientHeight, scrollHeight } = this.scrollEl;
      if (scrollTop + clientHeight >= scrollHeight - 240) {
        this._renderNextBatch();
      }
    });

    this.importBtn?.addEventListener('click', () => {
      this.fileInput.value = '';
      this.fileInput.click();
    });

    this.fileInput?.addEventListener('change', async () => {
      const files = Array.from(this.fileInput.files || []);
      if (files.length === 0) return;

      const validEntries = [];
      let skipped = 0;
      for (const file of files) {
        const rawText = await file.text();
        if (!rawText.includes('<svg')) {
          skipped++;
          continue;
        }
        const defaultName = file.name.replace(/\.svg$/i, '').replace(/[^a-zA-Z0-9 _-]/g, ' ').trim() || 'custom_emblem';
        validEntries.push({
          fileName: file.name,
          defaultName,
          rawText,
        });
      }

      if (validEntries.length === 0) {
        this.callbacks.showToast?.(files.length === 1
          ? 'Selected file is not a valid SVG'
          : 'None of the selected files are valid SVGs');
        return;
      }

      if (validEntries.length === 1) {
        this._showImportModal(validEntries[0].defaultName, validEntries[0].rawText);
      } else {
        this._showBulkImportModal(validEntries, skipped);
      }
    });
  }

  async init() {
    this.assetBase = await resolveAssetBase();
    this.favorites = await loadFavorites();

    let builtinMeta = {};
    try {
      const resp = await fetch(`${this.assetBase}SVGs/svg_data.json`);
      if (resp.ok) {
        builtinMeta = await resp.json();
      }
    } catch (err) {
      console.error('Failed to load SVGs/svg_data.json:', err);
    }

    const customs = await listCustomEmblems();
    const items = [];

    // Custom emblems appear first so user imports are immediately visible
    for (const c of customs.sort((a, b) => (b.createdAt || 0) - (a.createdAt || 0))) {
      items.push({
        stem: c.stem,
        stemLower: c.stem.toLowerCase(),
        tags: (c.tags || []).map((t) => String(t).toLowerCase()),
        tooltip: `${c.stem}${c.tags?.length ? ` (${c.tags.join(', ')})` : ''} [Custom]`,
        isCustom: true,
        svgText: c.svgText,
        thumbUrl: `data:image/svg+xml;charset=utf-8,${encodeURIComponent(normalizeSvgForImage(c.svgText))}`,
      });
    }

    // Built-in 1,410 PD/CC0 emblems
    const keys = Object.keys(builtinMeta);
    for (const stem of keys) {
      const entry = builtinMeta[stem] || {};
      const tags = Array.isArray(entry.tags) ? entry.tags.map((t) => String(t).toLowerCase()) : [];
      items.push({
        stem,
        stemLower: stem.toLowerCase(),
        tags,
        tooltip: `${stem.replace(/_/g, ' ')}${tags.length ? ` — ${tags.slice(0, 6).join(', ')}` : ''}`,
        isCustom: false,
        pngUrl: `${this.assetBase}SVGs_pngs/${encodeURIComponent(stem)}.png`,
        svgUrl: `${this.assetBase}SVGs/${encodeURIComponent(stem)}.svg`,
      });
    }

    this.allItems = items;
    this.applyFilter();
  }

  applyFilter() {
    const q = this.searchQuery;
    const favOnly = this.favsOnly;

    this.filteredItems = this.allItems.filter((item) => {
      if (favOnly && !this.favorites.has(item.stem)) return false;
      if (!q) return true;
      if (item.stemLower.includes(q)) return true;
      for (let i = 0; i < item.tags.length; i++) {
        if (item.tags[i].includes(q)) return true;
      }
      return false;
    });

    const total = this.allItems.length;
    const shown = this.filteredItems.length;
    if (this.countLabel) {
      this.countLabel.textContent = (q || favOnly)
        ? `${shown} / ${total} emblems`
        : `${total} emblems`;
    }

    this.gridEl.innerHTML = '';
    this.renderedCount = 0;
    if (this.scrollEl) this.scrollEl.scrollTop = 0;
    this._renderNextBatch();
  }

  _renderNextBatch() {
    const end = Math.min(this.filteredItems.length, this.renderedCount + BATCH_SIZE);
    const frag = document.createDocumentFragment();

    for (let i = this.renderedCount; i < end; i++) {
      frag.appendChild(this._createCell(this.filteredItems[i]));
    }

    this.gridEl.appendChild(frag);
    this.renderedCount = end;
  }

  _createCell(item) {
    const cell = document.createElement('div');
    cell.className = 'emblem-cell';
    cell.title = item.tooltip;
    cell.setAttribute('role', 'button');
    cell.setAttribute('tabindex', '0');

    const img = document.createElement('img');
    img.loading = 'lazy';
    img.decoding = 'async';
    img.alt = item.stem;
    img.src = item.isCustom ? item.thumbUrl : item.pngUrl;
    if (!item.isCustom) {
      img.onerror = () => {
        if (img.src !== item.svgUrl) img.src = item.svgUrl;
      };
    }
    cell.appendChild(img);

    // Star favorite button
    const isFav = this.favorites.has(item.stem);
    const starBtn = document.createElement('button');
    starBtn.type = 'button';
    starBtn.className = `emblem-star-btn${isFav ? ' is-fav' : ''}`;
    starBtn.title = isFav ? 'Remove from Favorites' : 'Add to Favorites';
    starBtn.innerHTML = this._starIcon(isFav);
    starBtn.addEventListener('click', async (e) => {
      e.stopPropagation();
      const nowFav = !this.favorites.has(item.stem);
      if (nowFav) this.favorites.add(item.stem);
      else this.favorites.delete(item.stem);
      starBtn.classList.toggle('is-fav', nowFav);
      starBtn.title = nowFav ? 'Remove from Favorites' : 'Add to Favorites';
      starBtn.innerHTML = this._starIcon(nowFav);
      await saveFavorites(this.favorites);
      if (this.favsOnly && !nowFav) {
        this.applyFilter();
      }
    });
    cell.appendChild(starBtn);

    if (item.isCustom) {
      const badge = document.createElement('span');
      badge.className = 'emblem-custom-badge';
      badge.textContent = 'Custom';
      cell.appendChild(badge);

      // Right-click or long-press to delete custom emblem (1:1 with desktop + mobile touch)
      const askDelete = (e) => {
        e.preventDefault();
        e.stopPropagation();
        this._confirmDeleteCustom(item);
      };
      cell.addEventListener('contextmenu', askDelete);

      let pressTimer = null;
      cell.addEventListener('pointerdown', (e) => {
        if (e.pointerType === 'touch') {
          pressTimer = setTimeout(() => askDelete(e), 600);
        }
      });
      cell.addEventListener('pointerup', () => clearTimeout(pressTimer));
      cell.addEventListener('pointercancel', () => clearTimeout(pressTimer));
      cell.addEventListener('pointermove', () => clearTimeout(pressTimer));
    }

    const selectItem = async () => {
      try {
        let svgText;
        if (item.isCustom) {
          svgText = item.svgText;
        } else if (this._svgTextCache.has(item.stem)) {
          svgText = this._svgTextCache.get(item.stem);
        } else {
          const resp = await fetch(item.svgUrl);
          if (!resp.ok) throw new Error('HTTP ' + resp.status);
          svgText = await resp.text();
          this._svgTextCache.set(item.stem, svgText);
        }
        this.callbacks.onSelectSvgText?.(svgText, item.stem);
      } catch (err) {
        console.error('Error loading emblem SVG:', err);
        this.callbacks.showToast?.('Could not load emblem SVG');
      }
    };

    cell.addEventListener('click', selectItem);
    cell.addEventListener('keydown', (e) => {
      if (e.key === 'Enter' || e.key === ' ') {
        e.preventDefault();
        selectItem();
      }
    });

    return cell;
  }

  _starIcon(filled) {
    return filled
      ? `<svg width="14" height="14" viewBox="0 0 24 24" fill="#f5c211" stroke="#b38600" stroke-width="1.6"><polygon points="12 2 15.09 8.26 22 9.27 17 14.14 18.18 21.02 12 17.77 5.82 21.02 7 14.14 2 9.27 8.91 8.26 12 2"/></svg>`
      : `<svg width="14" height="14" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><polygon points="12 2 15.09 8.26 22 9.27 17 14.14 18.18 21.02 12 17.77 5.82 21.02 7 14.14 2 9.27 8.91 8.26 12 2"/></svg>`;
  }

  _showImportModal(defaultName, rawSvgText) {
    const body = document.createElement('div');
    body.innerHTML = `
      <div class="modal-field">
        <label for="imp-name">Emblem Name</label>
        <input id="imp-name" type="text" value="${defaultName.replace(/"/g, '&quot;')}" />
      </div>
      <div class="modal-field">
        <label for="imp-tags">Search Tags (comma-separated)</label>
        <input id="imp-tags" type="text" placeholder="e.g. eagle, crest, custom" />
      </div>
      <label class="check-label">
        <input id="imp-merge" type="checkbox" checked />
        <span>Merge similar color shades for easy recoloring</span>
      </label>
    `;

    this.callbacks.openModal?.({
      title: 'Import Custom SVG Emblem',
      bodyEl: body,
      buttons: [
        { label: 'Cancel', className: 'btn' },
        {
          label: 'Import Emblem',
          className: 'btn suggested-action',
          onClick: async () => {
            const rawName = body.querySelector('#imp-name').value.trim() || defaultName;
            const stem = rawName.toLowerCase().replace(/[^a-z0-9_-]+/g, '_').replace(/^_+|_+$/g, '') || `custom_${Date.now()}`;
            const tags = body.querySelector('#imp-tags').value
              .split(',')
              .map((t) => t.trim().toLowerCase())
              .filter(Boolean);
            const merge = body.querySelector('#imp-merge').checked;
            const threshold = merge ? COLOR_CLUSTER_THRESHOLD : 2.0;
            const taggedSvg = tagSvgColors(rawSvgText, threshold);

            const rec = {
              stem,
              tags,
              svgText: taggedSvg,
              createdAt: Date.now(),
            };
            await putCustomEmblem(rec);

            // Replace existing or prepend
            this.allItems = this.allItems.filter((it) => !(it.isCustom && it.stem === stem));
            this.allItems.unshift({
              stem,
              stemLower: stem.toLowerCase(),
              tags,
              tooltip: `${stem}${tags.length ? ` (${tags.join(', ')})` : ''} [Custom]`,
              isCustom: true,
              svgText: taggedSvg,
              thumbUrl: `data:image/svg+xml;charset=utf-8,${encodeURIComponent(normalizeSvgForImage(taggedSvg))}`,
            });
            this.applyFilter();
            this.callbacks.showToast?.(`Imported custom emblem "${stem}"`);
          },
        },
      ],
    });
  }

  _showBulkImportModal(entries, skippedCount = 0) {
    const count = entries.length;
    const esc = (s) => String(s)
      .replace(/&/g, '&amp;')
      .replace(/</g, '&lt;')
      .replace(/>/g, '&gt;')
      .replace(/"/g, '&quot;');

    const body = document.createElement('div');
    const fileItemsHtml = entries
      .map((e) => `<div style="font-size:12px;opacity:0.8;white-space:nowrap;overflow:hidden;text-overflow:ellipsis;">${esc(e.fileName)}</div>`)
      .join('');
    const skippedNote = skippedCount > 0
      ? ` <span style="opacity:0.75;">(${skippedCount} non-SVG skipped)</span>`
      : '';

    body.innerHTML = `
      <div class="modal-field">
        <label>${count} SVG files selected${skippedNote}</label>
        <div style="max-height:110px;overflow-y:auto;padding:8px 10px;border-radius:8px;background:rgba(128,128,128,0.12);display:flex;flex-direction:column;gap:3px;">
          ${fileItemsHtml}
        </div>
      </div>
      <div class="modal-field">
        <label for="imp-bulk-tags">Shared Search Tags (comma-separated)</label>
        <input id="imp-bulk-tags" type="text" placeholder="e.g. hytale, faction, emblem" />
        <small style="opacity:0.7;display:block;margin-top:4px;">Applied to all ${count} emblems so you can find them together in search.</small>
      </div>
      <label class="check-label">
        <input id="imp-bulk-merge" type="checkbox" checked />
        <span>Merge similar color shades for easy recoloring</span>
      </label>
    `;

    this.callbacks.openModal?.({
      title: `Import ${count} Custom SVG Emblems`,
      bodyEl: body,
      buttons: [
        { label: 'Cancel', className: 'btn' },
        {
          label: `Import ${count} Emblems`,
          className: 'btn suggested-action',
          onClick: async () => {
            const tags = [...new Set(
              body.querySelector('#imp-bulk-tags').value
                .split(',')
                .map((t) => t.trim().toLowerCase())
                .filter(Boolean)
            )];
            const merge = body.querySelector('#imp-bulk-merge').checked;
            const threshold = merge ? COLOR_CLUSTER_THRESHOLD : 2.0;
            const baseTime = Date.now();

            // Iterate in reverse so items appear in selection order at the top
            for (let i = entries.length - 1; i >= 0; i--) {
              const entry = entries[i];
              const stem = entry.defaultName
                .toLowerCase()
                .replace(/[^a-z0-9_-]+/g, '_')
                .replace(/^_+|_+$/g, '') || `custom_${baseTime}_${i}`;
              const taggedSvg = tagSvgColors(entry.rawText, threshold);

              const rec = {
                stem,
                tags,
                svgText: taggedSvg,
                createdAt: baseTime + (entries.length - i),
              };
              await putCustomEmblem(rec);

              this.allItems = this.allItems.filter((it) => !(it.isCustom && it.stem === stem));
              this.allItems.unshift({
                stem,
                stemLower: stem.toLowerCase(),
                tags,
                tooltip: `${stem}${tags.length ? ` (${tags.join(', ')})` : ''} [Custom]`,
                isCustom: true,
                svgText: taggedSvg,
                thumbUrl: `data:image/svg+xml;charset=utf-8,${encodeURIComponent(normalizeSvgForImage(taggedSvg))}`,
              });
            }

            this.applyFilter();
            this.callbacks.showToast?.(`Imported ${count} custom emblems`);
          },
        },
      ],
    });
  }

  _confirmDeleteCustom(item) {
    const body = document.createElement('p');
    body.style.margin = '0';
    body.textContent = `Delete custom emblem "${item.stem}" from your library?`;

    this.callbacks.openModal?.({
      title: 'Delete Custom Emblem?',
      bodyEl: body,
      buttons: [
        { label: 'Cancel', className: 'btn' },
        {
          label: 'Delete',
          className: 'btn destructive',
          onClick: async () => {
            await deleteCustomEmblem(item.stem);
            this.allItems = this.allItems.filter((it) => !(it.isCustom && it.stem === item.stem));
            this.applyFilter();
            this.callbacks.showToast?.(`Deleted "${item.stem}"`);
          },
        },
      ],
    });
  }
}
