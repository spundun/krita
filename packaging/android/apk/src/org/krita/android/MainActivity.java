/*
 * This file is part of the KDE project
 * SPDX-FileCopyrightText: 2019 Sharaf Zaman <sharafzaz121@gmail.com>
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

package org.krita.android;

import android.app.ForegroundServiceStartNotAllowedException;
import android.app.ServiceStartNotAllowedException;
import android.content.Intent;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.ViewConfiguration;

import androidx.annotation.RequiresApi;

import org.qtproject.qt5.android.QtNative;
import org.qtproject.qt5.android.QtInputEventDispatcher;
import org.qtproject.qt5.android.bindings.QtActivity;

import org.libsdl.app.SDLAudioManager;

public class MainActivity extends QtActivity {

    private static final String TAG = "krita.MainActivity";

    private boolean haveLibsLoaded = false;
    private boolean serviceStarted = false;

    // Workaround for ChromeOS ARC fragmenting a single stylus stroke into
    // rapid ACTION_UP/ACTION_DOWN bursts. When the Android layer reports
    // a stylus ACTION_UP that is quickly followed by an ACTION_DOWN at a
    // nearby position, treat the pair as a continuation of the stroke:
    // discard both and forward a synthetic ACTION_MOVE in their place.
    private static final int STYLUS_DEBOUNCE_MS = 200;
    private static final float STYLUS_DEBOUNCE_DIST_PX = 300f;
    private final Handler mStylusHandler = new Handler(Looper.getMainLooper());
    private MotionEvent mPendingStylusUp = null;
    private long mPendingStylusUpEventTime = 0;
    private final Runnable mFlushPendingStylusUp = new Runnable() {
        @Override
        public void run() {
            if (mPendingStylusUp != null) {
                MotionEvent up = mPendingStylusUp;
                mPendingStylusUp = null;
                Log.d(TAG, String.format("[DEBOUNCE] timeout flush UP at (%.1f, %.1f)", up.getX(), up.getY()));
                MainActivity.super.dispatchTouchEvent(up);
                up.recycle();
            }
        }
    };

    private void flushPendingStylusUp() {
        if (mPendingStylusUp != null) {
            mStylusHandler.removeCallbacks(mFlushPendingStylusUp);
            MotionEvent up = mPendingStylusUp;
            mPendingStylusUp = null;
            Log.d(TAG, String.format("[DEBOUNCE] early flush UP at (%.1f, %.1f)", up.getX(), up.getY()));
            super.dispatchTouchEvent(up);
            up.recycle();
        }
    }

    private static boolean isStylusPointer(MotionEvent e) {
        if (e == null || e.getPointerCount() == 0) return false;
        final int t = e.getToolType(0);
        return t == MotionEvent.TOOL_TYPE_STYLUS || t == MotionEvent.TOOL_TYPE_ERASER;
    }

    @Override
    public void onCreate(Bundle savedInstanceState) {
        super.QT_ANDROID_DEFAULT_THEME = "DefaultTheme";

        // we have to do this before loading main()
        Intent i = getIntent();
        String uri = getUri(i);
        if (uri != null) {
            // this will be passed as a command line argument to main()
            i.putExtra("applicationArguments", uri);
        }

        SDLAudioManager.initialize();
        SDLAudioManager.setContext(this);
        SDLAudioManager.nativeSetupJNI();

        super.onCreate(savedInstanceState);
        Log.i(TAG, "TouchSlop: " + ViewConfiguration.get(this).getScaledTouchSlop());
        Log.i(TAG, "LibsLoaded");
        haveLibsLoaded = true;

        DonationHelper.getInstance();
    }

    @Override
    public void onStart() {
        super.onStart();

        // unlike onCreate where we did this before, this method is called several times throughout the
        // lifecycle of our app, but we intend to run this method only once (and in "Foreground").
        if (!serviceStarted) {
            serviceStarted  = true;
            // Full-screening the application here instead of after the main window is shown avoids
            // some ugly flicker as the Qt UI resizes itself.
            try {
                setFullScreen(true);
            } catch (Exception | UnsatisfiedLinkError e) {
                Log.e(TAG, "Failed to enter fullscreen", e);
            }
            // Keep the service started so in an unfortunate case where we're not allowed to start a
            // foreground service, we can try to continue without it.
            Intent docSaverServiceIntent = new Intent(this, DocumentSaverService.class);
            startService(docSaverServiceIntent);
        }
    }

    @Override
    protected void onNewIntent (Intent intent) {
        String uri = getUri(intent);
        if (uri != null) {
            JNIWrappers.openFileFromIntent(uri);
        }

        super.onNewIntent(intent);
    }

    private String getUri(Intent intent) {
        if (intent != null) {
            Uri fileUri = intent.getData();
            if (fileUri != null) {
                return fileUri.toString();
            }
        }
        return null;
    }

    @Override
    public void onPause() {
        super.onPause();
        // onPause() _is_ called when the app starts. If the native lib
        // isn't loaded, it crashes.
        if (haveLibsLoaded) {
            synchronized(this) {
                startServiceGeneric(DocumentSaverService.START_SAVING);
            }
        }
    }

    void startServiceGeneric(final String action) {
        Intent intent = new Intent(this, DocumentSaverService.class);
        intent.putExtra(action, true);
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
            startForegroundServiceS(intent);
        } else if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            startForegroundService(intent);
        } else {
            startService(intent);
        }
    }

    @RequiresApi(api = Build.VERSION_CODES.S)
    void startForegroundServiceS(Intent intent) {
        try {
            try {
                startForegroundService(intent);
            } catch (ForegroundServiceStartNotAllowedException e) {
                Log.w(TAG, "ForegroundServiceStartNotAllowedException: " + e);

                // The service is already running, so maybe try saving without trying to put it in
                // foreground. According to docs we should have a couple of minutes of runtime.
                startService(intent);
            }
        } catch (ServiceStartNotAllowedException e) {
            // We may not be allowed to start a background service either,
            // probably because onPause is called on an already-paused
            // application that is beyond the "couple of minutes" cutoff.
            Log.w(TAG, "ServiceStartNotAllowedException: " + e);
        }
    }

    @Override
    public void onDestroy() {
        // Docs say: this method will not be called if the activity's hosting process
        // is killed. This means, for us that the service has been stopped.

        // Diagnostic: log what kind of teardown this is. On ChromeOS ARC we've
        // observed rapid destroy+restart cycles; this captures whether Android
        // considers each one a config change, an explicit finish, or a plain destroy.
        Log.i(TAG, "[onDestroy] isChangingConfigurations=" + isChangingConfigurations()
                   + " isFinishing=" + isFinishing()
                   + " taskRoot=" + isTaskRoot());
        startServiceGeneric(DocumentSaverService.KILL_PROCESS);

        super.onDestroy();
    }

    @Override
    public boolean onKeyUp(final int keyCode, final KeyEvent event) {
        if (keyCode == KeyEvent.KEYCODE_BACK) {
            if (!JNIWrappers.hasMainWindowLoaded()) {
                // back button was pressed during splash screen, letting this
                // propagate leaves native side in an undefined state. So, it's
                // best we finish the activity here.
                finish();
            }
        }

        return super.onKeyUp(keyCode, event);
    }

    @Override
    public boolean dispatchTouchEvent(MotionEvent event) {
        logMotion("touch", event);
        if (isStylusPointer(event)) {
            final int action = event.getActionMasked();
            if (action == MotionEvent.ACTION_UP) {
                // Buffer: if a nearby ACTION_DOWN follows quickly, we'll
                // treat it as continuation and discard both.
                flushPendingStylusUp();
                mPendingStylusUp = MotionEvent.obtain(event);
                mPendingStylusUpEventTime = event.getEventTime();
                mStylusHandler.postDelayed(mFlushPendingStylusUp, STYLUS_DEBOUNCE_MS);
                Log.d(TAG, String.format("[DEBOUNCE] buffered UP at (%.1f, %.1f) t=%d", event.getX(), event.getY(), mPendingStylusUpEventTime));
                return true;
            }
            if (action == MotionEvent.ACTION_DOWN && mPendingStylusUp != null) {
                final long gap = event.getEventTime() - mPendingStylusUpEventTime;
                final float dx = event.getX() - mPendingStylusUp.getX();
                final float dy = event.getY() - mPendingStylusUp.getY();
                final float dist = (float) Math.sqrt(dx * dx + dy * dy);
                if (gap >= 0 && gap < STYLUS_DEBOUNCE_MS && dist < STYLUS_DEBOUNCE_DIST_PX) {
                    // Spurious UP/DOWN pair — merge by rewriting the DOWN as MOVE.
                    mStylusHandler.removeCallbacks(mFlushPendingStylusUp);
                    mPendingStylusUp.recycle();
                    mPendingStylusUp = null;
                    MotionEvent move = MotionEvent.obtain(event);
                    move.setAction(MotionEvent.ACTION_MOVE);
                    Log.d(TAG, String.format("[DEBOUNCE] merged DOWN->MOVE at (%.1f, %.1f) gap=%dms dist=%.1fpx", event.getX(), event.getY(), gap, dist));
                    final boolean handled = super.dispatchTouchEvent(move);
                    move.recycle();
                    return handled;
                } else {
                    Log.d(TAG, String.format("[DEBOUNCE] skip merge: gap=%dms dist=%.1fpx (thresholds %dms %.0fpx)", gap, dist, STYLUS_DEBOUNCE_MS, STYLUS_DEBOUNCE_DIST_PX));
                }
            }
        }
        // Any non-mergeable event (including non-stylus) flushes pending UP first.
        if (mPendingStylusUp != null) {
            flushPendingStylusUp();
        }
        return super.dispatchTouchEvent(event);
    }

    @Override
    public boolean onGenericMotionEvent(MotionEvent event) {
        logMotion("generic", event);
        // We manually pass these events to the QPA Android because,
        // android doesn't send events of type other than SOURCE_CLASS_POINTER
        // to the view which was just tapped. So, this view will never get to
        // QtSurface, because it doesn't claim focus.
        if (event.isFromSource(InputDevice.SOURCE_TOUCHPAD)) {
            return QtNative.getInputEventDispatcher().sendGenericMotionEvent(event, event.getDeviceId());
        }
        return super.onGenericMotionEvent(event);
    }

    private static void logMotion(String tag, MotionEvent e) {
        if (e == null) return;
        final int tool = e.getPointerCount() > 0 ? e.getToolType(0) : -1;
        final int source = e.getSource();
        // Suppress MOVE spam; keep downs/ups/hover-transitions + periodic samples.
        final int action = e.getActionMasked();
        final boolean verboseAction =
            action == MotionEvent.ACTION_DOWN ||
            action == MotionEvent.ACTION_UP ||
            action == MotionEvent.ACTION_HOVER_ENTER ||
            action == MotionEvent.ACTION_HOVER_EXIT ||
            action == MotionEvent.ACTION_CANCEL;
        if (!verboseAction && (e.getEventTime() % 100) != 0) {
            return;
        }
        final String name;
        switch (action) {
            case MotionEvent.ACTION_DOWN: name = "DOWN"; break;
            case MotionEvent.ACTION_UP: name = "UP"; break;
            case MotionEvent.ACTION_MOVE: name = "MOVE"; break;
            case MotionEvent.ACTION_HOVER_ENTER: name = "HOVER_ENTER"; break;
            case MotionEvent.ACTION_HOVER_EXIT: name = "HOVER_EXIT"; break;
            case MotionEvent.ACTION_HOVER_MOVE: name = "HOVER_MOVE"; break;
            case MotionEvent.ACTION_CANCEL: name = "CANCEL"; break;
            default: name = "act=" + action; break;
        }
        Log.d(TAG, String.format(
            "[JAVA-DIAG] %s %s x=%.1f y=%.1f p=%.3f tool=%d src=0x%x btns=0x%x dev=%d",
            tag, name, e.getX(), e.getY(), e.getPressure(),
            tool, source, e.getButtonState(), e.getDeviceId()));
    }

    public void onUserInteraction() {
    }

    public void copyAssets() {
        new ConfigsManager(this).handleAssets();
    }

    public static int getLongPressTimeout() {
        try {
            return ViewConfiguration.get(QtNative.activity()).getLongPressTimeout();
        } catch (Exception|UnsatisfiedLinkError e) {
            Log.e(TAG, "Exception getting long press timeout", e);
            return 500;
        }
    }

    public static boolean looksLikeXiaomiDevice() {
        return containsXiaomi(Build.BRAND) || containsXiaomi(Build.MANUFACTURER);
    }

    private static boolean containsXiaomi(String s) {
        return s != null && s.toLowerCase().contains("xiaomi");
    }
}
