// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

import {html} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import type {SettingsHookPageElement} from './hook_page.js';

export function getHtml(this: SettingsHookPageElement) {
  return html`<!--_html_template_start_-->
<settings-section page-title="$i18n{hookPageTitle}"
    class="cr-centered-card-container">
  <settings-toggle-button
      class="hr"
      pref-key="hacker_browser.js_hook.enabled"
      label="$i18n{hookEnabledLabel}"
      sub-label="$i18n{hookEnabledSubLabel}">
  </settings-toggle-button>

  <settings-toggle-button
      class="hr"
      pref-key="hacker_browser.js_hook.native_hooks"
      label="$i18n{hookNativeLabel}"
      sub-label="$i18n{hookNativeSubLabel}">
  </settings-toggle-button>

  <settings-toggle-button
      class="hr"
      pref-key="hacker_browser.js_hook.export_keys"
      label="$i18n{hookExportKeysLabel}"
      sub-label="$i18n{hookExportKeysWarning}">
  </settings-toggle-button>

  <settings-toggle-button
      class="hr"
      pref-key="hacker_browser.js_hook.stacktrace"
      label="$i18n{hookStacktraceLabel}"
      sub-label="$i18n{hookStacktraceSubLabel}">
  </settings-toggle-button>

  <div class="cr-row continuation">
    <div class="flex cr-padded-text">
      <div aria-hidden="true">$i18n{hookStackDepthLabel}</div>
    </div>
    <cr-input id="hbStackDepth" type="number" min="1" max="64"
        .value="${String(this.stackDepth_)}"
        @value-changed="${this.onStackDepthValueChanged_}">
    </cr-input>
  </div>

  <div class="cr-row hr">
    <div class="flex cr-padded-text">
      <div aria-hidden="true">$i18n{hookUrlsLabel}</div>
      <div class="secondary">$i18n{hookUrlsSubLabel}</div>
    </div>
  </div>
  <div class="cr-row continuation">
    <cr-input id="hbInput" class="flex" placeholder="$i18n{hookAddUrlPlaceholder}"
        .value="${this.newUrl_}"
        @value-changed="${this.onNewUrlValueChanged_}"
        @keydown="${this.onNewUrlKeydown_}">
    </cr-input>
    <div class="separator"></div>
    <cr-button @click="${this.onAddUrlClick_}">
      $i18n{hookAddUrlButton}
    </cr-button>
  </div>
  ${this.urls_.map((url, index) => html`
    <div class="cr-row continuation">
      <div class="flex url-item">${url}</div>
      <div class="separator"></div>
      <cr-icon-button iron-icon="cr:delete" data-index="${index}"
          title="$i18n{hookRemoveUrl}"
          @click="${this.onRemoveUrlClick_}">
      </cr-icon-button>
    </div>
  `)}

  <div class="cr-row hr">
    <div class="flex cr-padded-text">
      <div aria-hidden="true">$i18n{hookExcludeScriptsLabel}</div>
      <div class="secondary">$i18n{hookExcludeScriptsSubLabel}</div>
    </div>
  </div>
  <div class="cr-row continuation">
    <cr-input id="hbExcludeScriptInput" class="flex"
        placeholder="$i18n{hookAddExcludeScriptPlaceholder}"
        .value="${this.newExcludedScript_}"
        @value-changed="${this.onNewExcludedScriptValueChanged_}"
        @keydown="${this.onNewExcludedScriptKeydown_}">
    </cr-input>
    <div class="separator"></div>
    <cr-button @click="${this.onAddExcludedScriptClick_}">
      $i18n{hookAddUrlButton}
    </cr-button>
  </div>
  ${this.excludedScripts_.map((url, index) => html`
    <div class="cr-row continuation">
      <div class="flex url-item">${url}</div>
      <div class="separator"></div>
      <cr-icon-button iron-icon="cr:delete" data-index="${index}"
          title="$i18n{hookRemoveUrl}"
          @click="${this.onRemoveExcludedScriptClick_}">
      </cr-icon-button>
    </div>
  `)}

  <div class="cr-row hr">
    <div class="flex cr-padded-text">
      <div aria-hidden="true">$i18n{hookExcludeLabel}</div>
      <div class="secondary">$i18n{hookExcludeSubLabel}</div>
    </div>
  </div>
  <div class="cr-row continuation">
    <cr-input id="hbExcludeInput" class="flex"
        placeholder="$i18n{hookAddExcludePlaceholder}"
        .value="${this.newExcluded_}"
        @value-changed="${this.onNewExcludedValueChanged_}"
        @keydown="${this.onNewExcludedKeydown_}">
    </cr-input>
    <div class="separator"></div>
    <cr-button @click="${this.onAddExcludedClick_}">
      $i18n{hookAddUrlButton}
    </cr-button>
  </div>
  ${this.excluded_.map((cls, index) => html`
    <div class="cr-row continuation">
      <div class="flex url-item">${cls}</div>
      <div class="separator"></div>
      <cr-icon-button iron-icon="cr:delete" data-index="${index}"
          title="$i18n{hookRemoveUrl}"
          @click="${this.onRemoveExcludedClick_}">
      </cr-icon-button>
    </div>
  `)}
</settings-section>
<!--_html_template_end_-->`;
}
