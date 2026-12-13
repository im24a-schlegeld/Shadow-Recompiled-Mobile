package io.github.foxworkshop.shadowrecomp;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.Shader;
import android.graphics.Typeface;
import android.util.SparseArray;
import android.view.DisplayCutout;
import android.view.MotionEvent;
import android.view.View;
import android.view.WindowInsets;
import java.util.ArrayList;
import java.util.List;

final class TouchControls extends View {
    // Button bits follow SDL_GamepadButton. The JNI bridge uses the two high bits for triggers.
    private static final int A = 0, B = 1, X = 2, Y = 3, BACK = 4, START = 6;
    private static final int L3 = 7, R3 = 8, LB = 9, RB = 10;
    private static final int UP = 11, DOWN = 12, LEFT = 13, RIGHT = 14, LT = 27, RT = 28;
    private static final int LEFT_STICK = -1, CAMERA = -2, MENU_GESTURE = -5;
    private static final int TOGGLE_TOUCH = -3, TOGGLE_EXTRAS = -4;
    private static final int RED = 0xC5C8333E;
    private static final int DARK = 0xB91A191B;

    // Ordinals are shared with AndroidTouchGamepad::Mode.
    private enum Mode { HIDDEN, CINEMATIC, TITLE, MENU, LEGACY_MENU, STAGE_SELECT, GAMEPLAY, GAME_DATA }
    private static final Mode[] MODES = Mode.values();

    private static native void setGamepadState(boolean enabled, int buttons,
            int leftX, int leftY);
    private static native int getMode();
    private static native void tapMenu(float x, float y);
    private static native void addCameraSwipe(float dx, float dy);

    private enum Shape { FACE, KEY, DPAD }

    private static final class Button {
        final String label;
        final int id;
        final float x, y, halfWidth, halfHeight;
        final Shape shape;
        final boolean extra;
        final Shader gradient, reflection;

        Button(String label, int id, float x, float y, float halfWidth, float halfHeight,
                Shape shape, boolean extra, int top, int bottom) {
            this.label = label;
            this.id = id;
            this.x = x;
            this.y = y;
            this.halfWidth = halfWidth;
            this.halfHeight = halfHeight;
            this.shape = shape;
            this.extra = extra;
            gradient = new LinearGradient(x, y - halfHeight, x, y + halfHeight,
                    top, bottom, Shader.TileMode.CLAMP);
            reflection = shape == Shape.FACE
                    ? new LinearGradient(x, y - .82f * halfHeight, x, y - .12f * halfHeight,
                            0xBDEFF3EE, 0x04FFFFFF, Shader.TileMode.CLAMP)
                    : null;
        }

        boolean contains(float touchX, float touchY) {
            float dx = touchX - x;
            float dy = touchY - y;
            return shape == Shape.FACE ? dx * dx + dy * dy <= halfWidth * halfWidth
                    : Math.abs(dx) <= halfWidth && Math.abs(dy) <= halfHeight;
        }
    }

    private static final class Hold {
        final int control;
        final float x, y;
        float dx, dy, lastX, lastY;
        long cameraLastMotionMs;

        Hold(int control, float x, float y) {
            this.control = control;
            this.x = this.lastX = x;
            this.y = this.lastY = y;
        }
    }

    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final List<Button> buttons = new ArrayList<>();
    private final SparseArray<Hold> holds = new SparseArray<>();
    private boolean enabled = true;
    private boolean showExtras;
    private Mode mode = Mode.HIDDEN;
    private float unit, stickY, dpadX, dpadY;
    private final Runnable refreshMode = new Runnable() {
        @Override
        public void run() {
            updateMode();
            updateCameraHold();
            postDelayed(this, 50);
        }
    };
    private int insetLeft, insetTop, insetRight, insetBottom;

    TouchControls(Context context) {
        super(context);
        paint.setTextAlign(Paint.Align.CENTER);
        paint.setTypeface(Typeface.create("sans-serif-condensed", Typeface.BOLD));
        setContentDescription("Touch gamepad");
    }

    @Override
    protected void onAttachedToWindow() {
        super.onAttachedToWindow();
        post(refreshMode);
    }

    @Override
    protected void onDetachedFromWindow() {
        removeCallbacks(refreshMode);
        super.onDetachedFromWindow();
    }

    private void updateMode() {
        Mode next = MODES[getMode()];
        if (next != mode) {
            mode = next;
            showExtras = false;
            clearTouches();
        }
    }

    @Override
    public WindowInsets onApplyWindowInsets(WindowInsets insets) {
        DisplayCutout cutout = insets.getDisplayCutout();
        int left = cutout == null ? 0 : cutout.getSafeInsetLeft();
        int top = cutout == null ? 0 : cutout.getSafeInsetTop();
        int right = cutout == null ? 0 : cutout.getSafeInsetRight();
        int bottom = cutout == null ? 0 : cutout.getSafeInsetBottom();
        if (left != insetLeft || top != insetTop || right != insetRight || bottom != insetBottom) {
            insetLeft = left;
            insetTop = top;
            insetRight = right;
            insetBottom = bottom;
            layoutControls(getWidth(), getHeight());
        }
        return super.onApplyWindowInsets(insets);
    }

    @Override
    protected void onSizeChanged(int width, int height, int oldWidth, int oldHeight) {
        super.onSizeChanged(width, height, oldWidth, oldHeight);
        layoutControls(width, height);
    }

    private void layoutControls(int width, int height) {
        buttons.clear();
        float right = width - insetRight;
        float bottom = height - insetBottom;
        unit = Math.min((bottom - insetTop) / 12f, (right - insetLeft) / 20f);
        clearTouches();
        if (unit <= 0) {
            return;
        }

        float center = width * .5f;
        float topBar = insetTop + .58f * unit;
        key("TOUCH", TOGGLE_TOUCH, center, topBar, .88f, .34f, false);
        key("\u2699\uFE0E", TOGGLE_EXTRAS, right - .87f * unit, topBar, .64f, .34f, false);

        float faceX = right - 2.78f * unit;
        float faceY = bottom - 5.70f * unit;
        float step = 1.46f * unit;
        face("A", A, faceX, faceY + step, 0xF17DAD37, 0xEE264C22);
        face("B", B, faceX + step, faceY, 0xF1C84334, 0xEE651E1D);
        face("X", X, faceX - step, faceY, 0xF1518BB2, 0xEE224163);
        face("Y", Y, faceX, faceY - step, 0xF1D8B443, 0xEE80601B);

        float menuY = bottom - .86f * unit;
        key("B", B, insetLeft + .94f * unit, menuY, .62f, .38f, false);
        key("Y", Y, insetLeft + .94f * unit, menuY, .62f, .38f, false);
        key("A", A, right - .94f * unit, menuY, .62f, .38f, false);

        stickY = bottom - 1.84f * unit;
        dpadX = insetLeft + 1.64f * unit;
        dpadY = bottom - 4.62f * unit;
        float arm = .63f * unit;
        direction("\u25B2", UP, dpadX, dpadY - arm, .29f, .34f);
        direction("\u25BC", DOWN, dpadX, dpadY + arm, .29f, .34f);
        direction("\u25C2", LEFT, dpadX - arm, dpadY, .34f, .29f);
        direction("\u25B8", RIGHT, dpadX + arm, dpadY, .34f, .29f);

        float triggerY = bottom - 6.13f * unit;
        key("LT", LT, insetLeft + 1.64f * unit, triggerY, .79f, .40f, false);
        key("RT", RT, right - 1.64f * unit, bottom - 2.95f * unit, .79f, .40f, false);
        key("Ⅱ", START, right - 2.42f * unit, topBar, .62f, .34f, false);

        float extraY = bottom - 2.12f * unit;
        key("L3", L3, center - 2.17f * unit, extraY, .55f, .41f, true);
        key("LB", LB, center - .73f * unit, extraY, .60f, .41f, true);
        key("RB", RB, center + .73f * unit, extraY, .60f, .41f, true);
        key("R3", R3, center + 2.17f * unit, extraY, .55f, .41f, true);
        key("BACK", BACK, center - 2.10f * unit, bottom - .69f * unit, .82f, .39f, true);
    }

    private void face(String label, int id, float x, float y, int top, int bottom) {
        add(label, id, x, y, .68f, .68f, Shape.FACE, false, top, bottom);
    }

    private void key(String label, int id, float x, float y, float w, float h, boolean extra) {
        add(label, id, x, y, w, h, Shape.KEY, extra, DARK, DARK);
    }

    private void direction(String label, int id, float x, float y, float w, float h) {
        add(label, id, x, y, w, h, Shape.DPAD, false, DARK, DARK);
    }

    private void add(String label, int id, float x, float y, float w, float h, Shape shape,
            boolean extra, int top, int bottom) {
        buttons.add(new Button(label, id, x, y, w * unit, h * unit, shape, extra, top, bottom));
    }

    void hideForController() {
        setEnabledForTouch(false);
    }

    private void setEnabledForTouch(boolean visible) {
        if (enabled != visible) {
            enabled = visible;
            clearTouches();
        }
    }

    @Override
    public void onWindowFocusChanged(boolean focused) {
        super.onWindowFocusChanged(focused);
        clearTouches();
    }

    void clearTouches() {
        setGamepadState(false, 0, 0, 0);
        holds.clear();
        publish();
    }

    private boolean visible(Button button) {
        // SHADOW_HIDE_DEFAULT_TRIGGERS
        if (mode == Mode.GAMEPLAY && !showExtras &&
                (button.id == LT || button.id == RT)) {
            return false;
        }
        if (button.id == TOGGLE_TOUCH) {
            return !enabled || showExtras;
        }
        if (!enabled || mode.ordinal() < Mode.MENU.ordinal()) {
            return false;
        }
        if (button.id == TOGGLE_EXTRAS) {
            return showExtras;
        }
        if (mode == Mode.GAMEPLAY || showExtras) {
            return button.shape == Shape.FACE || (button.id > Y
                    && (showExtras || (!button.extra && button.shape != Shape.DPAD)));
        }
        int backButton = mode == Mode.MENU ? B : Y;
        return button.shape == Shape.KEY && (button.id == A || button.id == backButton);
    }

    private boolean hasVisibleButton(int id) {
        for (Button button : buttons) {
            if (button.id == id && visible(button)) {
                return true;
            }
        }
        return false;
    }

    @Override
    protected void onDraw(Canvas canvas) {
        super.onDraw(canvas);
        if (unit <= 0) {
            return;
        }
        if (enabled && mode == Mode.GAMEPLAY) {
            drawStick(canvas, insetLeft + 2.90f * unit, stickY);
        }
        for (Button button : buttons) {
            if (visible(button)) {
                drawButton(canvas, button);
            }
        }
    }

    private void drawButton(Canvas canvas, Button button) {
        boolean pressed = find(button.id) != null || (button.id == TOGGLE_EXTRAS && showExtras);
        if (button.shape != Shape.FACE) {
            drawKey(canvas, button, pressed);
            return;
        }
        float stroke = .028f * unit;
        canvas.save();
        canvas.translate(0, pressed ? .055f * unit : 0);
        silhouette(canvas, 0xDA111013, button, stroke * 3);
        paint.setShader(button.gradient);
        shape(canvas, button, 0);
        paint.setShader(null);

        float radius = button.halfWidth;
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(.055f * unit);
        silhouette(canvas, 0x65312A26, button, -stroke * 2);
        paint.setStyle(Paint.Style.FILL);
        paint.setShader(button.reflection);
        canvas.drawOval(button.x - .65f * radius, button.y - .79f * radius,
                button.x + .56f * radius, button.y - .25f * radius, paint);
        paint.setShader(null);

        if (pressed) {
            silhouette(canvas, 0x300C0A08, button, 0);
        }
        float size = .56f * unit;
        label(canvas, button.label, button.x, button.y + .023f * unit, size, 0xCC111013);
        label(canvas, button.label, button.x, button.y, size, 0xFFF2EEE7);
        canvas.restore();
    }

    private void drawKey(Canvas canvas, Button button, boolean pressed) {
        silhouette(canvas, pressed ? 0xDB4A2327 : DARK, button, 0);
        String text = button.id == TOGGLE_TOUCH && !enabled ? "TOUCH ON"
                : button.id == TOGGLE_EXTRAS && showExtras ? "×" : button.label;
        label(canvas, text, button.x, button.y, .34f * unit, 0xFFECE7E2);
    }

    private void silhouette(Canvas canvas, int color, Button button, float padding) {
        paint.setColor(color);
        shape(canvas, button, padding);
    }

    private void shape(Canvas canvas, Button button, float padding) {
        if (button.shape == Shape.FACE) {
            canvas.drawCircle(button.x, button.y, button.halfWidth + padding, paint);
        } else {
            float corner = (button.shape == Shape.DPAD ? .06f : .13f) * unit;
            canvas.drawRoundRect(button.x - button.halfWidth - padding,
                    button.y - button.halfHeight - padding, button.x + button.halfWidth + padding,
                    button.y + button.halfHeight + padding, corner, corner, paint);
        }
    }

    private void label(Canvas canvas, String text, float x, float y, float size, int color) {
        paint.setTextSize(size);
        paint.setColor(color);
        canvas.drawText(text, x, y - (paint.ascent() + paint.descent()) * .5f, paint);
    }

    private void drawStick(Canvas canvas, float restX, float restY) {
        Hold hold = find(LEFT_STICK);
        float x = hold == null ? restX : hold.x;
        float y = hold == null ? restY : hold.y;
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(.03f * unit);
        paint.setColor(hold == null ? 0x589E9394 : 0xB9DECCC9);
        canvas.drawCircle(x, y, .91f * unit, paint);
        paint.setStyle(Paint.Style.FILL);

        if (hold != null) {
            paint.setColor(DARK);
            canvas.drawCircle(x + hold.dx, y + hold.dy, .38f * unit, paint);
            paint.setColor(RED);
            canvas.drawCircle(x + hold.dx, y + hold.dy, .10f * unit, paint);
        }
    }

    private Hold find(int control) {
        for (int i = 0; i < holds.size(); i++) {
            Hold hold = holds.valueAt(i);
            if (hold.control == control) {
                return hold;
            }
        }
        return null;
    }

    @Override
    public boolean onTouchEvent(MotionEvent event) {
        updateMode();
        int action = event.getActionMasked();
        if (action == MotionEvent.ACTION_CANCEL) {
            clearTouches();
            return true;
        }

        switch (action) {
            case MotionEvent.ACTION_DOWN:
            case MotionEvent.ACTION_POINTER_DOWN:
                int pointer = event.getActionIndex();
                Hold hold = assign(event.getX(pointer), event.getY(pointer));
                if (hold == null) {
                    return action != MotionEvent.ACTION_DOWN;
                }
                if (hold.control == TOGGLE_TOUCH) {
                    setEnabledForTouch(!enabled);
                    return true;
                }
                if (hold.control == TOGGLE_EXTRAS) {
                    showExtras = !showExtras;
                    for (int i = holds.size() - 1; i >= 0; i--) {
                        int control = holds.valueAt(i).control;
                        if (control >= 0 && !hasVisibleButton(control)) {
                            holds.removeAt(i);
                        }
                    }
                    break;
                }
                holds.put(event.getPointerId(pointer), hold);
                break;
            case MotionEvent.ACTION_MOVE:
                for (int i = 0; i < event.getPointerCount(); i++) {
                    Hold held = holds.get(event.getPointerId(i));
                    if (held == null) {
                        continue;
                    }
                    float x = event.getX(i);
                    float y = event.getY(i);
                    if (held.control == CAMERA) {
                        moveCamera(held, x, y);
                    } else if (held.control == LEFT_STICK) {
                        float dx = x - held.x;
                        float dy = y - held.y;
                        float scale = unit / Math.max(unit, (float) Math.hypot(dx, dy));
                        held.dx = dx * scale;
                        held.dy = dy * scale;
                    }
                }
                break;
            case MotionEvent.ACTION_UP:
            case MotionEvent.ACTION_POINTER_UP:
                int up = event.getActionIndex();
                int id = event.getPointerId(up);
                Hold released = holds.get(id);
                holds.remove(id);
                if (released != null) {
                    if (released.control == CAMERA) {
                        moveCamera(released, event.getX(up), event.getY(up));
                    } else if (released.control == MENU_GESTURE) {
                        int command = menuCommand(released, event.getX(up), event.getY(up));
                        if (command >= 0) {
                            publish(1 << command);
                        }
                    }
                }
                break;
            default:
                return false;
        }

        publish();
        return true;
    }

    private Hold assign(float x, float y) {
        for (Button button : buttons) {
            boolean cornerShortcut = button.id == TOGGLE_EXTRAS && enabled
                    && mode.ordinal() >= Mode.MENU.ordinal();
            if ((cornerShortcut || visible(button)) && button.contains(x, y)) {
                return new Hold(button.id, x, y);
            }
        }
        if (!enabled || unit <= 0) {
            return null;
        }
        if (mode == Mode.TITLE || mode == Mode.CINEMATIC) {
            return find(START) == null ? new Hold(START, x, y) : null;
        }
        if (mode == Mode.MENU || mode == Mode.LEGACY_MENU
                || mode == Mode.STAGE_SELECT || mode == Mode.GAME_DATA) {
            return find(MENU_GESTURE) == null ? new Hold(MENU_GESTURE, x, y) : null;
        }
        if (mode != Mode.GAMEPLAY) {
            return null;
        }
        if (x < getWidth() * .5f && find(LEFT_STICK) == null) {
            return new Hold(LEFT_STICK, x, y);
        }
        if (x >= getWidth() * .5f && find(CAMERA) == null) {
            return new Hold(CAMERA, x, y);
        }
        return null;
    }

    // Normal swipe pulses; sustained drag becomes a stick.
    private void updateCameraHold() {
        if (!enabled || mode != Mode.GAMEPLAY || unit <= 0) return;
        Hold held = find(CAMERA);
        if (held == null || held.cameraLastMotionMs == 0) return;
        if (android.os.SystemClock.uptimeMillis() - held.cameraLastMotionMs < 180) return;
        float dx = (held.lastX - held.x) / unit;
        float dy = (held.lastY - held.y) / unit;
        float distance = (float) Math.hypot(dx, dy);
        if (distance < .35f) return;
        float strength = Math.min(1f, Math.max(.65f, distance));
        addCameraSwipe(dx * strength / distance, dy * strength / distance);
    }

    private void moveCamera(Hold held, float x, float y) {
        float dx = x - held.lastX;
        float dy = y - held.lastY;
        held.lastX = x;
        held.lastY = y;
        if (dx != 0 || dy != 0) {
            if (held.cameraLastMotionMs == 0 || Math.hypot(dx, dy) >= .025f * unit) {
                held.cameraLastMotionMs = android.os.SystemClock.uptimeMillis();
            }
            addCameraSwipe(5f * dx / unit, 5f * dy / unit);
        }
    }

    private int menuCommand(Hold held, float x, float y) {
        float dx = x - held.x;
        float dy = y - held.y;
        if (Math.max(Math.abs(dx), Math.abs(dy)) < .40f * unit) {
            tapMenu(x / getWidth(), y / getHeight());
            return -1;
        }
        if (Math.abs(dx) > Math.abs(dy)) {
            return dx > 0 ? RIGHT : LEFT;
        }
        return dy > 0 ? DOWN : UP;
    }

    private void publish() {
        publish(0);
    }

    private void publish(int pressed) {
        for (int i = 0; i < holds.size(); i++) {
            int control = holds.valueAt(i).control;
            if (control >= 0) {
                pressed |= 1 << control;
            }
        }

        Hold left = find(LEFT_STICK);
        setGamepadState(enabled && hasWindowFocus(), pressed,
                axis(left == null ? 0 : left.dx), axis(left == null ? 0 : left.dy));
        invalidate();
    }

    private int axis(float offset) {
        return unit > 0 ? Math.round(32767f * offset / unit) : 0;
    }
}
