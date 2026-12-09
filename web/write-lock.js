// SPDX-License-Identifier: MIT
/**
 * @file Password unlock for changes. Without an unlocked session the page shows values only,
 * and the gateway itself refuses controller writes and MQTT settings. The session identifier
 * is kept in sessionStorage, so closing the tab or the browser locks the page again; the
 * gateway also ends it 10 minutes after the unlock or the last change.
 */

const UNLOCK_KEY = 'tech-unlock';

/**
 * Reports whether this tab holds a session that the gateway has confirmed.
 * @returns {boolean} true while changes are unlocked.
 */
const unlocked = () => !!appState.session && appState.unlockSeconds !== null;

/**
 * Builds headers for a request that the gateway guards.
 * @param {Object} extra Additional headers, for example Content-Type.
 * @returns {Object} Headers with the request token and, when present, the unlock session.
 */
function guardedHeaders(extra = {}) {
    const headers = { ...extra, 'X-Tech-Token': appState.meta.token || '' };

    if (appState.session) {
        headers['X-Tech-Unlock'] = appState.session;
    }

    return headers;
}

/**
 * Stores or clears this tab's session and redraws the page in the matching mode.
 * @param {string} session Session identifier from the gateway, or an empty string to lock.
 * @param {number|null} seconds Remaining unlock time in seconds, or null when locked.
 * @returns {void} No return value.
 */
function setSession(session, seconds) {
    appState.session = session;
    appState.unlockSeconds = session ? seconds : null;

    if (!session) {
        appState.drafts.clear();
    }

    try {
        if (session) {
            sessionStorage.setItem(UNLOCK_KEY, session);
        } else {
            sessionStorage.removeItem(UNLOCK_KEY);
        }
    } catch {}

    lockChrome();
    render();
}

/**
 * Locks the page when the gateway refused a request because the session has ended.
 * @param {Object} body Parsed JSON response body.
 * @returns {boolean} true when the response reported a locked session.
 */
function lockedResponse(body) {
    if (!body || (body.code !== 'locked' && body.error !== 'locked')) {
        return false;
    }

    setSession('', null);
    $('message').textContent = tr('expired');
    return true;
}

/**
 * Updates the lock button and password dialog for the current language and state.
 * @returns {void} No return value.
 */
function lockChrome() {
    const button = $('lock-toggle'),
        open = unlocked();
    button.textContent = open
        ? `🔓 ${tr('lock')} · ${Math.max(1, Math.ceil(appState.unlockSeconds / 60))} ${tr('minutes')}`
        : `🔒 ${tr('unlock')}`;
    button.title = open ? tr('lockHint') : tr('unlockTitle');
    button.classList.toggle('unlocked', open);
    $('unlock-title').textContent = tr('unlockTitle');
    $('unlock-hint').textContent = tr('unlockHint');
    $('unlock-label').textContent = tr('password');
    $('unlock-submit').textContent = tr('unlock');
}

/**
 * Opens the password dialog; nothing is sent until the form is submitted.
 * @param {Function|null} after Optional callback to run after a successful unlock.
 * @returns {void} No return value.
 */
function openUnlock(after) {
    appState.afterUnlock = after || null;
    lockChrome();
    $('unlock-password').value = '';
    $('unlock-error').textContent = '';
    $('unlock-dialog').showModal();
}

/**
 * Sends the password and, on success, stores the session and closes the dialog.
 * @returns {Promise<void>} Resolves after the attempt; failures are shown in the dialog.
 */
async function submitUnlock() {
    $('unlock-submit').disabled = true;

    try {
        const response = await fetch('/api/unlock', {
            method: 'POST',
            headers: guardedHeaders({ 'Content-Type': 'application/json' }),
            body: JSON.stringify({ password: $('unlock-password').value }),
        });
        const result = await response.json();
        $('unlock-password').value = '';

        if (result.code !== 'unlocked') {
            $('unlock-error').textContent =
                result.code === 'wrong_password'
                    ? tr('wrongPassword')
                    : result.code === 'locked_out'
                      ? `${tr('lockedOut')} ${Math.ceil(result.seconds / 60)} ${tr('minutes')}`
                      : result.code === 'lock_disabled'
                        ? tr('lockDisabled')
                        : formatResult(result);
            return;
        }

        $('unlock-dialog').close();
        $('message').textContent = '';
        setSession(result.session, result.seconds);
        const after = appState.afterUnlock;
        appState.afterUnlock = null;

        if (after) {
            after();
        }
    } catch (e) {
        $('unlock-error').textContent = e.message;
    } finally {
        $('unlock-submit').disabled = false;
    }
}

/**
 * Ends the session on the gateway; the page is locked even if the request fails.
 * @returns {Promise<void>} Resolves after the page has been locked.
 */
async function lockNow() {
    const headers = guardedHeaders();
    setSession('', null);

    try {
        await fetch('/api/lock', { method: 'POST', headers });
    } catch {}
}

/**
 * Restores this tab's session and binds the lock button and password form.
 *
 * Call once after the DOM exists. A restored session counts as unlocked only after the
 * next menu load confirms it.
 * @returns {void} No return value.
 */
function initializeWriteLock() {
    try {
        appState.session = sessionStorage.getItem(UNLOCK_KEY) || '';
    } catch {}

    $('lock-toggle').onclick = () => (unlocked() ? lockNow() : openUnlock(null));
    $('unlock-close').onclick = () => $('unlock-dialog').close();
    $('unlock-form').onsubmit = (e) => {
        e.preventDefault();
        submitUnlock();
    };
}
