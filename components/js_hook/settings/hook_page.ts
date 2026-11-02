// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

/**
 * @fileoverview Hacker Browser (#0009) — 'settings-hook-page': a página de
 * chrome://settings/hook. Liga/desliga o hook de chamadas JS, gerencia a lista
 * de padrões de URL monitorados e o toggle de exportar material de chaves.
 * Overlay para chrome/browser/resources/settings/hook_page/ (customize.py).
 */
import 'chrome://resources/cr_elements/cr_button/cr_button.js';
import 'chrome://resources/cr_elements/cr_input/cr_input.js';
import 'chrome://resources/cr_elements/cr_icon_button/cr_icon_button.js';

import type {CrInputElement} from 'chrome://resources/cr_elements/cr_input/cr_input.js';
import '../controls/settings_toggle_button.js';
import '../settings_page/settings_section.js';

import {WebUiListenerMixinLit} from 'chrome://resources/cr_elements/web_ui_listener_mixin_lit.js';
import {CrLitElement} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import {getSearchManager} from '../search_settings.js';
import {PrefService, PrefServiceObserverMixinLit} from '../settings.js';
import type {SettingsPlugin} from '../settings_main/settings_plugin.js';

import {getCss} from './hook_page.css.js';
import {getHtml} from './hook_page.html.js';

const MONITORED_URLS_PREF = 'hacker_browser.js_hook.monitored_urls';
const EXCLUDED_CLASSES_PREF = 'hacker_browser.js_hook.excluded_classes';
const EXCLUDED_SCRIPTS_PREF = 'hacker_browser.js_hook.excluded_scripts';
const STACK_DEPTH_PREF = 'hacker_browser.js_hook.stacktrace_depth';

const SettingsHookPageElementBase =
    PrefServiceObserverMixinLit(WebUiListenerMixinLit(CrLitElement));

export class SettingsHookPageElement extends SettingsHookPageElementBase
    implements SettingsPlugin {
  static get is() {
    return 'settings-hook-page';
  }

  static override get styles() {
    return getCss();
  }

  override render() {
    return getHtml.bind(this)();
  }

  static override get properties() {
    return {
      urls_: {type: Array},
      newUrl_: {type: String},
      excludedScripts_: {type: Array},
      newExcludedScript_: {type: String},
      excluded_: {type: Array},
      newExcluded_: {type: String},
      stackDepth_: {type: Number},
    };
  }

  protected accessor urls_: string[] = [];
  protected accessor newUrl_: string = '';
  protected accessor excludedScripts_: string[] = [];
  protected accessor newExcludedScript_: string = '';
  protected accessor excluded_: string[] = [];
  protected accessor newExcluded_: string = '';
  protected accessor stackDepth_: number = 5;

  override connectedCallback() {
    super.connectedCallback();
    // addPrefObserver dispara com o valor atual na inicialização e a cada
    // mudança. Guardamos o ARRAY (pref.value), não o PrefObject inteiro.
    this.addPrefObserver<string[]>(MONITORED_URLS_PREF, pref => {
      this.urls_ = pref.value ? [...pref.value] : [];
    });
    this.addPrefObserver<string[]>(EXCLUDED_SCRIPTS_PREF, pref => {
      this.excludedScripts_ = pref.value ? [...pref.value] : [];
    });
    this.addPrefObserver<string[]>(EXCLUDED_CLASSES_PREF, pref => {
      this.excluded_ = pref.value ? [...pref.value] : [];
    });
    this.addPrefObserver<number>(STACK_DEPTH_PREF, pref => {
      this.stackDepth_ = (pref.value ?? 5);
    });
  }

  protected onStackDepthValueChanged_(e: CustomEvent<{value: string}>) {
    const n = Number(e.detail.value);
    // Ignora intermediários inválidos (vazio, 0, fora de 1..64) enquanto digita:
    // não grava nem reseta o campo. Só persiste valores válidos.
    if (!Number.isFinite(n) || n < 1 || n > 64) {
      return;
    }
    const v = Math.round(n);
    this.stackDepth_ = v;
    PrefService.getInstance().setPrefValue(STACK_DEPTH_PREF, v);
  }

  protected onNewUrlValueChanged_(e: CustomEvent<{value: string}>) {
    this.newUrl_ = e.detail.value;
  }

  protected onNewUrlKeydown_(e: KeyboardEvent) {
    if (e.key === 'Enter') {
      this.onAddUrlClick_();
    }
  }

  protected onAddUrlClick_() {
    // Lê o input direto (robusto, independe do timing do value-changed).
    const input =
        this.shadowRoot.querySelector<CrInputElement>('#hbInput');
    const value = ((input && input.value) || this.newUrl_ || '').trim();
    if (!value) {
      return;
    }
    PrefService.getInstance().appendPrefListItem(MONITORED_URLS_PREF, value);
    this.newUrl_ = '';
    if (input) {
      input.value = '';
    }
  }

  protected onRemoveUrlClick_(e: Event) {
    const index =
        Number((e.currentTarget as HTMLElement).dataset['index']);
    const current =
        PrefService.getInstance().getPref<string[]>(MONITORED_URLS_PREF).value;
    PrefService.getInstance().setPrefValue(
        MONITORED_URLS_PREF, current.filter((_, i) => i !== index));
  }

  protected onNewExcludedScriptValueChanged_(e: CustomEvent<{value: string}>) {
    this.newExcludedScript_ = e.detail.value;
  }

  protected onNewExcludedScriptKeydown_(e: KeyboardEvent) {
    if (e.key === 'Enter') {
      this.onAddExcludedScriptClick_();
    }
  }

  protected onAddExcludedScriptClick_() {
    const input = this.shadowRoot.querySelector<CrInputElement>(
        '#hbExcludeScriptInput');
    const value =
        ((input && input.value) || this.newExcludedScript_ || '').trim();
    if (!value) {
      return;
    }
    PrefService.getInstance().appendPrefListItem(EXCLUDED_SCRIPTS_PREF, value);
    this.newExcludedScript_ = '';
    if (input) {
      input.value = '';
    }
  }

  protected onRemoveExcludedScriptClick_(e: Event) {
    const index = Number((e.currentTarget as HTMLElement).dataset['index']);
    const current =
        PrefService.getInstance().getPref<string[]>(EXCLUDED_SCRIPTS_PREF).value;
    PrefService.getInstance().setPrefValue(
        EXCLUDED_SCRIPTS_PREF, current.filter((_, i) => i !== index));
  }

  protected onNewExcludedValueChanged_(e: CustomEvent<{value: string}>) {
    this.newExcluded_ = e.detail.value;
  }

  protected onNewExcludedKeydown_(e: KeyboardEvent) {
    if (e.key === 'Enter') {
      this.onAddExcludedClick_();
    }
  }

  protected onAddExcludedClick_() {
    const input =
        this.shadowRoot.querySelector<CrInputElement>('#hbExcludeInput');
    const value = ((input && input.value) || this.newExcluded_ || '').trim();
    if (!value) {
      return;
    }
    PrefService.getInstance().appendPrefListItem(EXCLUDED_CLASSES_PREF, value);
    this.newExcluded_ = '';
    if (input) {
      input.value = '';
    }
  }

  protected onRemoveExcludedClick_(e: Event) {
    const index =
        Number((e.currentTarget as HTMLElement).dataset['index']);
    const current =
        PrefService.getInstance().getPref<string[]>(EXCLUDED_CLASSES_PREF).value;
    PrefService.getInstance().setPrefValue(
        EXCLUDED_CLASSES_PREF, current.filter((_, i) => i !== index));
  }

  // SettingsPlugin implementation
  async searchContents(query: string) {
    const searchRequest = await getSearchManager().search(query, this);
    return searchRequest.getSearchResult();
  }
}

declare global {
  interface HTMLElementTagNameMap {
    'settings-hook-page': SettingsHookPageElement;
  }
}

customElements.define(SettingsHookPageElement.is, SettingsHookPageElement);
