package io.github.foxworkshop.shadowrecomp;

import android.content.Context;
import android.content.pm.ActivityInfo;
import android.os.Bundle;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.SurfaceHolder;
import android.view.ViewGroup;
import org.libsdl.app.SDLActivity;
import org.libsdl.app.SDLSurface;

public final class ShadowActivity extends SDLActivity {
    private TouchControls touchControls;
    private static native void updateRenderSurface(boolean available);

    @Override
    protected SDLSurface createSDLSurface(Context context) {
        return new SDLSurface(context) {
            @Override
            public void surfaceChanged(SurfaceHolder holder, int format, int width, int height) {
                super.surfaceChanged(holder, format, width, height);
                updateRenderSurface(width > 0 && height > 0);
            }

            @Override
            public void surfaceDestroyed(SurfaceHolder holder) {
                updateRenderSurface(false);
                super.surfaceDestroyed(holder);
            }
        };
    }

    @Override
    public void setOrientationBis(int width, int height, boolean resizable, String hint) {
        setRequestedOrientation(ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE);
    }

    @Override
    protected String[] getLibraries() {
        return new String[] {"SDL3", "ShadowRecomp"};
    }

    @Override
    protected void onCreate(Bundle state) {
        getExternalFilesDir(null);
        // SHADOW_TURNIP_STARTUP
        try {
            android.system.Os.setenv("SHADOW_TURNIP_LIBDIR", getApplicationInfo().nativeLibraryDir, true);
            if (getIntent().getBooleanExtra("turnipNoUbwc", true)) {
                android.system.Os.setenv("TU_DEBUG", "noubwc", true);
            } else {
                android.system.Os.unsetenv("TU_DEBUG");
            }
            android.util.Log.i("SHADOW_TURNIP", "TU_DEBUG=" + android.system.Os.getenv("TU_DEBUG"));
        } catch (android.system.ErrnoException e) {
            android.util.Log.e("SHADOW_TURNIP", "Environment setup failed", e);
        }
        super.onCreate(state);
        if (mLayout != null) {
            touchControls = new TouchControls(this);
            mLayout.addView(touchControls, new ViewGroup.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
            setWindowStyle(true);
        }
    }

    @Override
    public void onWindowFocusChanged(boolean focused) {
        super.onWindowFocusChanged(focused);
        if (touchControls == null) {
            return;
        }
        if (focused) {
            setWindowStyle(true);
        } else {
            touchControls.clearTouches();
        }
    }

    @Override
    protected void onPause() {
        if (touchControls != null) {
            touchControls.clearTouches();
        }
        super.onPause();
    }

    @Override
    public boolean dispatchKeyEvent(KeyEvent event) {
        if (touchControls != null && event.isFromSource(InputDevice.SOURCE_GAMEPAD)
                && event.getAction() == KeyEvent.ACTION_DOWN && KeyEvent.isGamepadButton(event.getKeyCode())) {
            touchControls.hideForController();
        }
        return super.dispatchKeyEvent(event);
    }
}
