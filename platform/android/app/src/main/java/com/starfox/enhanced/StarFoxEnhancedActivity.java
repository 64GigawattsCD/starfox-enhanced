package com.starfox.enhanced;

import android.os.Build;
import android.os.Bundle;
import android.content.pm.ApplicationInfo;
import android.view.View;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import org.libsdl.app.SDLActivity;
import org.json.JSONArray;
import org.json.JSONObject;
import java.io.File;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.Iterator;

public final class StarFoxEnhancedActivity extends SDLActivity {
    // Only debuggable installations accept an app-private validation file.
    // No exported Intent extra can set native arguments or environment values.
    @Override
    protected String[] getArguments() {
        if ((getApplicationInfo().flags & ApplicationInfo.FLAG_DEBUGGABLE) == 0) {
            return super.getArguments();
        }
        File config = new File(getFilesDir(), "starfox-validation.json");
        if (!config.isFile()) return super.getArguments();
        try {
            if (config.length() > 65536) throw new IllegalArgumentException("Validation file too large");
            JSONObject settings = new JSONObject(new String(
                Files.readAllBytes(config.toPath()), StandardCharsets.UTF_8));
            JSONArray arguments = settings.optJSONArray("arguments");
            int count = arguments == null ? 0 : arguments.length();
            if (count > 64) throw new IllegalArgumentException("Too many validation arguments");
            String[] result = new String[count];
            for (int i = 0; i < count; ++i) result[i] = arguments.getString(i);
            JSONObject environment = settings.optJSONObject("environment");
            if (environment != null) {
                Iterator<String> names = environment.keys();
                while (names.hasNext()) {
                    String name = names.next();
                    if (!(name.startsWith("STARFOX_") || name.equals("SDL_AUDIO_DRIVER")
                            || name.equals("SDL_AUDIODRIVER"))) {
                        throw new IllegalArgumentException("Unsupported validation variable: " + name);
                    }
                    nativeSetenv(name, environment.getString(name));
                }
            }
            return result;
        } catch (Exception error) {
            throw new IllegalArgumentException("Invalid Star Fox validation configuration", error);
        }
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        hideSystemBars();
    }

    @Override
    protected void onResume() {
        super.onResume();
        hideSystemBars();
        // The controller can be absent until the decor attaches. Retry after
        // attachment, including when returning from Android's document picker.
        getWindow().getDecorView().post(() -> {
            if (!isDestroyed() && !isFinishing()) hideSystemBars();
        });
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) hideSystemBars();
    }

    @SuppressWarnings("deprecation")
    private void hideSystemBars() {
        final Window window = getWindow();
        window.addFlags(WindowManager.LayoutParams.FLAG_FULLSCREEN);
        window.clearFlags(WindowManager.LayoutParams.FLAG_FORCE_NOT_FULLSCREEN);
        if (Build.VERSION.SDK_INT >= 28) {
            final WindowManager.LayoutParams attributes = window.getAttributes();
            attributes.layoutInDisplayCutoutMode = Build.VERSION.SDK_INT >= 30
                ? WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_ALWAYS
                : WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
            window.setAttributes(attributes);
        }
        if (Build.VERSION.SDK_INT >= 30) {
            window.setDecorFitsSystemWindows(false);
            final WindowInsetsController controller = window.getDecorView().getWindowInsetsController();
            if (controller != null) {
                controller.setSystemBarsBehavior(
                    WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
                controller.hide(WindowInsets.Type.systemBars());
            }
        } else {
            window.getDecorView().setSystemUiVisibility(
                View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_LAYOUT_STABLE);
        }
    }
}
