// Project Hub Controller (1:1 with src/startup_window.c)

import { listSavedFlags, deleteSavedFlag, resolveAssetBase } from './storage.js';
import { flagProjectFromJson, renderFlagToPngDataUrl } from './flag_data.js';

function formatRelativeTime(timestamp) {
  if (!timestamp) return 'Modified recently';
  const diffSec = Math.max(0, Math.floor((Date.now() - timestamp) / 1000));
  if (diffSec < 60) return 'Modified just now';
  const mins = Math.floor(diffSec / 60);
  if (mins < 60) return `Modified ${mins} min${mins === 1 ? '' : 's'} ago`;
  const hrs = Math.floor(mins / 60);
  if (hrs < 24) return `Modified ${hrs} hour${hrs === 1 ? '' : 's'} ago`;
  const days = Math.floor(hrs / 24);
  if (days < 30) return `Modified ${days} day${days === 1 ? '' : 's'} ago`;
  return `Modified ${new Date(timestamp).toLocaleDateString()}`;
}

export class ProjectHub {
  constructor(callbacks = {}) {
    this.callbacks = callbacks; // { onNew, onRandom, onOpenFile, onOpenSaved, showToast, openModal }
    this.savedFlags = [];
    this.searchQuery = '';

    this.logoEl = document.getElementById('hub-logo');
    this.gridEl = document.getElementById('hub-grid');
    this.emptyEl = document.getElementById('hub-empty');
    this.countLabel = document.getElementById('hub-count-label');
    this.searchInput = document.getElementById('hub-search-input');

    document.getElementById('hub-header-new-btn')?.addEventListener('click', () => this.callbacks.onNew?.());
    document.getElementById('hub-new-btn')?.addEventListener('click', () => this.callbacks.onNew?.());
    document.getElementById('hub-random-btn')?.addEventListener('click', () => this.callbacks.onRandom?.());
    document.getElementById('hub-open-btn')?.addEventListener('click', () => this.callbacks.onOpenFile?.());
    document.getElementById('hub-refresh-btn')?.addEventListener('click', () => this.refresh());

    this.searchInput?.addEventListener('input', () => {
      this.searchQuery = this.searchInput.value.trim().toLowerCase();
      this.render();
    });
  }

  async init() {
    const base = await resolveAssetBase();
    if (this.logoEl) {
      this.logoEl.src = `${base}logo.png`;
      this.logoEl.onerror = () => {
        this.logoEl.src = './icon.svg';
      };
    }
    await this.refresh();
  }

  async refresh() {
    this.savedFlags = await listSavedFlags();
    this.render();
  }

  render() {
    const q = this.searchQuery;
    const filtered = this.savedFlags.filter((f) => !q || (f.name || '').toLowerCase().includes(q));

    const total = this.savedFlags.length;
    if (this.countLabel) {
      this.countLabel.textContent = `${total} saved flag${total === 1 ? '' : 's'}`;
    }

    this.gridEl.innerHTML = '';

    if (filtered.length === 0) {
      this.emptyEl.classList.remove('hidden');
      const titleEl = this.emptyEl.querySelector('h3');
      const descEl = this.emptyEl.querySelector('p');
      if (total > 0 && q) {
        titleEl.textContent = 'No Matching Flags';
        descEl.textContent = `No saved flags match "${this.searchInput.value.trim()}".`;
      } else {
        titleEl.textContent = 'No Saved Flags Yet';
        descEl.textContent = 'Create a new flag or save your work to access it here with visual previews.';
      }
      return;
    }

    this.emptyEl.classList.add('hidden');

    for (const rec of filtered) {
      const card = document.createElement('article');
      card.className = 'flag-card';

      const prev = document.createElement('div');
      prev.className = 'flag-card-preview';
      const img = document.createElement('img');
      img.alt = rec.name;
      if (rec.previewDataUrl) {
        img.src = rec.previewDataUrl;
      } else if (rec.json) {
        try {
          const proj = flagProjectFromJson(rec.json);
          renderFlagToPngDataUrl(proj, 360).then((url) => { img.src = url; });
        } catch {}
      }
      prev.appendChild(img);
      card.appendChild(prev);

      const footer = document.createElement('div');
      footer.className = 'flag-card-footer';

      const meta = document.createElement('div');
      meta.className = 'flag-card-meta';
      const nameEl = document.createElement('div');
      nameEl.className = 'flag-card-name';
      nameEl.textContent = rec.name || 'Untitled Flag';
      const timeEl = document.createElement('div');
      timeEl.className = 'flag-card-time';
      timeEl.textContent = formatRelativeTime(rec.updatedAt);
      meta.appendChild(nameEl);
      meta.appendChild(timeEl);
      footer.appendChild(meta);

      const delBtn = document.createElement('button');
      delBtn.type = 'button';
      delBtn.className = 'icon-btn flat flag-card-delete';
      delBtn.title = 'Delete Flag Project';
      delBtn.innerHTML = `<svg width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><polyline points="3 6 5 6 21 6"/><path d="M19 6l-1 14a2 2 0 0 1-2 2H8a2 2 0 0 1-2-2L5 6"/><path d="M10 11v6M14 11v6"/><path d="M9 6V4a1 1 0 0 1 1-1h4a1 1 0 0 1 1 1v2"/></svg>`;
      delBtn.addEventListener('click', (e) => {
        e.stopPropagation();
        this._confirmDelete(rec);
      });
      footer.appendChild(delBtn);

      card.appendChild(footer);
      card.addEventListener('click', () => this.callbacks.onOpenSaved?.(rec));
      this.gridEl.appendChild(card);
    }
  }

  _confirmDelete(rec) {
    const body = document.createElement('p');
    body.style.margin = '0';
    body.textContent = `Permanently delete "${rec.name}" from saved flags?`;

    this.callbacks.openModal?.({
      title: 'Delete Flag Project?',
      bodyEl: body,
      buttons: [
        { label: 'Cancel', className: 'btn' },
        {
          label: 'Delete',
          className: 'btn destructive',
          onClick: async () => {
            await deleteSavedFlag(rec.id);
            await this.refresh();
            this.callbacks.showToast?.('Flag project deleted');
          },
        },
      ],
    });
  }
}
