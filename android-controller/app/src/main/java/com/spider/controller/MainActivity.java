package com.spider.controller;

import android.annotation.SuppressLint;
import android.content.SharedPreferences;
import android.content.res.ColorStateList;
import android.graphics.Color;
import android.graphics.drawable.GradientDrawable;
import android.os.Bundle;
import android.os.SystemClock;
import android.text.TextUtils;
import android.view.HapticFeedbackConstants;
import android.view.LayoutInflater;
import android.view.MotionEvent;
import android.view.View;
import android.widget.LinearLayout;
import android.widget.TextView;

import androidx.annotation.NonNull;
import androidx.appcompat.app.AppCompatActivity;
import androidx.core.content.ContextCompat;
import androidx.core.graphics.Insets;
import androidx.core.view.ViewCompat;
import androidx.core.view.WindowCompat;
import androidx.core.view.WindowInsetsCompat;

import com.google.android.material.bottomsheet.BottomSheetDialog;
import com.google.android.material.button.MaterialButton;
import com.google.android.material.card.MaterialCardView;
import com.google.android.material.slider.Slider;
import com.google.android.material.textfield.TextInputEditText;

import java.util.ArrayList;
import java.util.List;

public class MainActivity extends AppCompatActivity {

    private static final String PREFS_NAME = "spider_prefs";
    private static final String KEY_HOST = "host";
    private static final String KEY_PORT = "port";
    private static final String DEFAULT_HOST = "192.168.1.101";
    private static final int DEFAULT_PORT = 8266;

    private static final int[] STANDBY_ANGLES = {70, 90, 90, 110, 110, 90, 90, 70};
    private static final int[] ZERO_ANGLES = {135, 45, 135, 45, 45, 135, 45, 135};
    private static final String[] SERVO_LABELS = {
            "舵机 0 · D1", "舵机 1 · D2", "舵机 2 · D3", "舵机 3 · D4",
            "舵机 4 · D5", "舵机 5 · D6", "舵机 6 · D7", "舵机 7 · D8"
    };

    private static final long SLIDER_THROTTLE_MS = 45L;

    private enum ButtonCategory {
        MOTION_DIAL,
        MOTION_TURN,
        POSE_AMBER,
        INTERACT_EMERALD,
        DANCE_VIOLET,
        STOP_HUB
    }

    private static final class ButtonBinding {
        final MaterialButton button;
        final ButtonCategory category;

        ButtonBinding(MaterialButton button, ButtonCategory category) {
            this.button = button;
            this.category = category;
        }
    }

    private SpiderTcpClient tcpClient;
    private SharedPreferences prefs;
    private String currentHost = DEFAULT_HOST;
    private int currentPort = DEFAULT_PORT;

    private TextView tvEndpoint;
    private MaterialCardView cardConnectPill;
    private View viewStatusDot;
    private TextView tvConnectionStatus;
    private TextView tvFeedback;
    private TextView tvActiveBadge;

    private final List<ButtonBinding> highlightableButtons = new ArrayList<>();
    private final int[] lastServoAngles = STANDBY_ANGLES.clone();
    private final long[] lastServoSendMs = new long[8];

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        WindowCompat.setDecorFitsSystemWindows(getWindow(), false);
        setContentView(R.layout.activity_main);

        applySystemBarInsets();

        prefs = getSharedPreferences(PREFS_NAME, MODE_PRIVATE);
        currentHost = prefs.getString(KEY_HOST, DEFAULT_HOST);
        currentPort = prefs.getInt(KEY_PORT, DEFAULT_PORT);

        bindViews();
        updateEndpointText();

        tcpClient = new SpiderTcpClient(this, this::renderConnectionState);
        renderConnectionState(SpiderTcpClient.State.DISCONNECTED, getString(R.string.hint_connect_first));
    }

    @Override
    protected void onDestroy() {
        super.onDestroy();
        if (tcpClient != null) {
            tcpClient.shutdown();
        }
    }

    private void applySystemBarInsets() {
        View contentContainer = findViewById(R.id.contentContainer);
        View bottomDock = findViewById(R.id.bottomDock);
        final int initTop = contentContainer.getPaddingTop();
        final int initBottom = bottomDock.getPaddingBottom();

        ViewCompat.setOnApplyWindowInsetsListener(findViewById(R.id.rootWindow), (v, insets) -> {
            Insets bars = insets.getInsets(WindowInsetsCompat.Type.systemBars());
            contentContainer.setPadding(
                    contentContainer.getPaddingLeft(),
                    initTop + bars.top,
                    contentContainer.getPaddingRight(),
                    contentContainer.getPaddingBottom()
            );
            bottomDock.setPadding(
                    bottomDock.getPaddingLeft(),
                    bottomDock.getPaddingTop(),
                    bottomDock.getPaddingRight(),
                    initBottom + bars.bottom
            );
            return insets;
        });
    }

    private void bindViews() {
        tvEndpoint = findViewById(R.id.tvEndpoint);
        cardConnectPill = findViewById(R.id.cardConnectPill);
        viewStatusDot = findViewById(R.id.viewStatusDot);
        tvConnectionStatus = findViewById(R.id.tvConnectionStatus);
        tvFeedback = findViewById(R.id.tvFeedback);
        tvActiveBadge = findViewById(R.id.tvActiveBadge);

        attachPressScale(cardConnectPill);
        cardConnectPill.setOnClickListener(v -> {
            v.performHapticFeedback(HapticFeedbackConstants.VIRTUAL_KEY);
            if (tcpClient.getState() == SpiderTcpClient.State.CONNECTED
                    || tcpClient.getState() == SpiderTcpClient.State.CONNECTING) {
                tcpClient.disconnect();
            } else {
                tcpClient.connect(currentHost, currentPort);
            }
        });

        View btnSettings = findViewById(R.id.btnSettings);
        attachPressScale(btnSettings);
        btnSettings.setOnClickListener(v -> {
            v.performHapticFeedback(HapticFeedbackConstants.VIRTUAL_KEY);
            showConnectionSheet();
        });

        View btnCal = findViewById(R.id.btnServoCalibration);
        attachPressScale(btnCal);
        btnCal.setOnClickListener(v -> {
            v.performHapticFeedback(HapticFeedbackConstants.VIRTUAL_KEY);
            showServoCalibrationSheet();
        });

        // 运动操控（冰川蓝）& 急停（绯红）
        bindCommandButton(R.id.btnTurnLeft, 'a', "左转", ButtonCategory.MOTION_TURN);
        bindCommandButton(R.id.btnTurnRight, 'c', "右转", ButtonCategory.MOTION_TURN);
        bindCommandButton(R.id.btnForward, 'b', "前进", ButtonCategory.MOTION_DIAL);
        bindCommandButton(R.id.btnMoveLeft, 'd', "左移", ButtonCategory.MOTION_DIAL);
        bindCommandButton(R.id.btnBackward, 'e', "后退", ButtonCategory.MOTION_DIAL);
        bindCommandButton(R.id.btnMoveRight, 'f', "右移", ButtonCategory.MOTION_DIAL);
        bindCommandButton(R.id.btnStop, 'g', "待机中", ButtonCategory.STOP_HUB);

        // 姿态保持（琥珀暖金）
        bindCommandButton(R.id.btnLie, 'j', "趴下", ButtonCategory.POSE_AMBER);
        bindCommandButton(R.id.btnSleep, 'l', "睡觉", ButtonCategory.POSE_AMBER);
        bindCommandButton(R.id.btnZero, 'p', "零位校准", ButtonCategory.POSE_AMBER);

        // 互动动作（翡翠青绿）
        bindCommandButton(R.id.btnGreet, 'h', "打招呼", ButtonCategory.INTERACT_EMERALD);
        bindCommandButton(R.id.btnPushup, 'i', "俯卧撑", ButtonCategory.INTERACT_EMERALD);
        bindCommandButton(R.id.btnFight, 'k', "战斗", ButtonCategory.INTERACT_EMERALD);

        // 舞蹈表演（极光紫罗兰）
        bindCommandButton(R.id.btnDance1, 'm', "跳舞 1", ButtonCategory.DANCE_VIOLET);
        bindCommandButton(R.id.btnDance2, 'n', "跳舞 2", ButtonCategory.DANCE_VIOLET);
        bindCommandButton(R.id.btnDance3, 'o', "跳舞 3", ButtonCategory.DANCE_VIOLET);
    }

    private void bindCommandButton(int viewId, char cmd, String label, ButtonCategory category) {
        MaterialButton btn = findViewById(viewId);
        ButtonBinding binding = new ButtonBinding(btn, category);
        if (category != ButtonCategory.STOP_HUB) {
            highlightableButtons.add(binding);
        }
        attachPressScale(btn);

        btn.setOnClickListener(v -> {
            v.performHapticFeedback(HapticFeedbackConstants.VIRTUAL_KEY);
            if (!tcpClient.isConnected()) {
                tvFeedback.setText("请先点击右上角连接");
                return;
            }
            tcpClient.sendAction(cmd);
            tvActiveBadge.setText(label);
            tvActiveBadge.setTextColor(getCategoryAccent(category));
            if (cmd == 'g') {
                tvFeedback.setText("已停下并切回待机");
                System.arraycopy(STANDBY_ANGLES, 0, lastServoAngles, 0, 8);
                clearActiveHighlight();
            } else {
                tvFeedback.setText("正在执行 · " + label);
                if (cmd == 'p') {
                    System.arraycopy(ZERO_ANGLES, 0, lastServoAngles, 0, 8);
                }
                setActiveHighlight(binding);
            }
        });
    }

    private int getCategoryAccent(ButtonCategory category) {
        switch (category) {
            case POSE_AMBER:
                return ContextCompat.getColor(this, R.color.cat_pose_accent);
            case INTERACT_EMERALD:
                return ContextCompat.getColor(this, R.color.cat_interact_accent);
            case DANCE_VIOLET:
                return ContextCompat.getColor(this, R.color.cat_dance_accent);
            case STOP_HUB:
                return ContextCompat.getColor(this, R.color.stop_icon);
            case MOTION_DIAL:
            case MOTION_TURN:
            default:
                return ContextCompat.getColor(this, R.color.cat_motion_accent);
        }
    }

    @SuppressLint("ClickableViewAccessibility")
    private void attachPressScale(View view) {
        view.setOnTouchListener((v, event) -> {
            int action = event.getActionMasked();
            if (action == MotionEvent.ACTION_DOWN) {
                v.animate().scaleX(0.95f).scaleY(0.95f).setDuration(90).start();
            } else if (action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_CANCEL) {
                v.animate().scaleX(1f).scaleY(1f).setDuration(120).start();
            }
            return false;
        });
    }

    private void clearActiveHighlight() {
        int textPrimary = ContextCompat.getColor(this, R.color.text_primary);
        for (ButtonBinding item : highlightableButtons) {
            MaterialButton btn = item.button;
            switch (item.category) {
                case MOTION_DIAL:
                    btn.setBackgroundTintList(ColorStateList.valueOf(Color.TRANSPARENT));
                    btn.setTextColor(Color.parseColor("#BAE6FD"));
                    btn.setIconTint(ColorStateList.valueOf(ContextCompat.getColor(this, R.color.cat_motion_accent)));
                    break;
                case MOTION_TURN:
                    btn.setBackgroundTintList(ColorStateList.valueOf(ContextCompat.getColor(this, R.color.cat_motion_bg)));
                    btn.setStrokeColor(ColorStateList.valueOf(ContextCompat.getColor(this, R.color.cat_motion_stroke)));
                    btn.setStrokeWidth(dpToPx(1));
                    btn.setTextColor(Color.parseColor("#E0F2FE"));
                    break;
                case POSE_AMBER:
                    btn.setBackgroundTintList(ColorStateList.valueOf(ContextCompat.getColor(this, R.color.cat_pose_bg)));
                    btn.setStrokeColor(ColorStateList.valueOf(ContextCompat.getColor(this, R.color.cat_pose_stroke)));
                    btn.setStrokeWidth(dpToPx(1));
                    btn.setTextColor(textPrimary);
                    break;
                case INTERACT_EMERALD:
                    btn.setBackgroundTintList(ColorStateList.valueOf(ContextCompat.getColor(this, R.color.cat_interact_bg)));
                    btn.setStrokeColor(ColorStateList.valueOf(ContextCompat.getColor(this, R.color.cat_interact_stroke)));
                    btn.setStrokeWidth(dpToPx(1));
                    btn.setTextColor(textPrimary);
                    break;
                case DANCE_VIOLET:
                    btn.setBackgroundTintList(ColorStateList.valueOf(ContextCompat.getColor(this, R.color.cat_dance_bg)));
                    btn.setStrokeColor(ColorStateList.valueOf(ContextCompat.getColor(this, R.color.cat_dance_stroke)));
                    btn.setStrokeWidth(dpToPx(1));
                    btn.setTextColor(textPrimary);
                    break;
                default:
                    break;
            }
        }
    }

    private void setActiveHighlight(ButtonBinding active) {
        clearActiveHighlight();
        MaterialButton btn = active.button;
        int accent = getCategoryAccent(active.category);

        switch (active.category) {
            case MOTION_DIAL:
                btn.setBackgroundTintList(ColorStateList.valueOf(ContextCompat.getColor(this, R.color.cat_motion_bg_active)));
                btn.setTextColor(Color.WHITE);
                btn.setIconTint(ColorStateList.valueOf(Color.WHITE));
                break;
            case MOTION_TURN:
                btn.setBackgroundTintList(ColorStateList.valueOf(ContextCompat.getColor(this, R.color.cat_motion_bg_active)));
                btn.setStrokeColor(ColorStateList.valueOf(accent));
                btn.setStrokeWidth(dpToPx(1.5f));
                btn.setTextColor(accent);
                break;
            case POSE_AMBER:
                btn.setBackgroundTintList(ColorStateList.valueOf(ContextCompat.getColor(this, R.color.cat_pose_bg_active)));
                btn.setStrokeColor(ColorStateList.valueOf(accent));
                btn.setStrokeWidth(dpToPx(1.5f));
                btn.setTextColor(accent);
                break;
            case INTERACT_EMERALD:
                btn.setBackgroundTintList(ColorStateList.valueOf(ContextCompat.getColor(this, R.color.cat_interact_bg_active)));
                btn.setStrokeColor(ColorStateList.valueOf(accent));
                btn.setStrokeWidth(dpToPx(1.5f));
                btn.setTextColor(accent);
                break;
            case DANCE_VIOLET:
                btn.setBackgroundTintList(ColorStateList.valueOf(ContextCompat.getColor(this, R.color.cat_dance_bg_active)));
                btn.setStrokeColor(ColorStateList.valueOf(accent));
                btn.setStrokeWidth(dpToPx(1.5f));
                btn.setTextColor(accent);
                break;
            default:
                break;
        }
    }

    private void renderConnectionState(SpiderTcpClient.State state, String message) {
        int bgColor;
        int strokeColor;
        int dotColor;
        int textColor;
        String pillText;

        switch (state) {
            case CONNECTED:
                bgColor = ContextCompat.getColor(this, R.color.status_connected_bg);
                strokeColor = ContextCompat.getColor(this, R.color.status_connected_stroke);
                dotColor = ContextCompat.getColor(this, R.color.status_connected_dot);
                textColor = ContextCompat.getColor(this, R.color.status_connected_text);
                pillText = getString(R.string.status_connected);
                break;
            case CONNECTING:
                bgColor = ContextCompat.getColor(this, R.color.status_connecting_bg);
                strokeColor = ContextCompat.getColor(this, R.color.status_connecting_stroke);
                dotColor = ContextCompat.getColor(this, R.color.status_connecting_dot);
                textColor = ContextCompat.getColor(this, R.color.status_connecting_text);
                pillText = getString(R.string.status_connecting);
                break;
            case ERROR:
                bgColor = ContextCompat.getColor(this, R.color.status_error_bg);
                strokeColor = ContextCompat.getColor(this, R.color.status_error_stroke);
                dotColor = ContextCompat.getColor(this, R.color.status_error_dot);
                textColor = ContextCompat.getColor(this, R.color.status_error_text);
                pillText = "重试";
                clearActiveHighlight();
                break;
            case DISCONNECTED:
            default:
                bgColor = ContextCompat.getColor(this, R.color.status_disconnected_bg);
                strokeColor = ContextCompat.getColor(this, R.color.status_disconnected_stroke);
                dotColor = ContextCompat.getColor(this, R.color.status_disconnected_dot);
                textColor = ContextCompat.getColor(this, R.color.status_disconnected_text);
                pillText = getString(R.string.status_disconnected);
                clearActiveHighlight();
                break;
        }

        cardConnectPill.setCardBackgroundColor(bgColor);
        cardConnectPill.setStrokeColor(strokeColor);
        tvConnectionStatus.setText(pillText);
        tvConnectionStatus.setTextColor(textColor);
        if (viewStatusDot.getBackground() instanceof GradientDrawable) {
            ((GradientDrawable) viewStatusDot.getBackground().mutate()).setColor(dotColor);
        }
        if (!TextUtils.isEmpty(message)) {
            tvFeedback.setText(message);
        }
    }

    private void updateEndpointText() {
        tvEndpoint.setText(currentHost + ":" + currentPort);
    }

    private void showConnectionSheet() {
        BottomSheetDialog dialog = new BottomSheetDialog(this);
        View sheet = LayoutInflater.from(this).inflate(R.layout.sheet_connection, null);
        dialog.setContentView(sheet);

        TextInputEditText etHost = sheet.findViewById(R.id.etHost);
        TextInputEditText etPort = sheet.findViewById(R.id.etPort);
        etHost.setText(currentHost);
        etPort.setText(String.valueOf(currentPort));

        sheet.findViewById(R.id.btnResetDefault).setOnClickListener(v -> {
            etHost.setText(DEFAULT_HOST);
            etPort.setText(String.valueOf(DEFAULT_PORT));
        });

        sheet.findViewById(R.id.btnSaveConnect).setOnClickListener(v -> {
            String host = etHost.getText() == null ? "" : etHost.getText().toString().trim();
            String portStr = etPort.getText() == null ? "" : etPort.getText().toString().trim();
            if (host.isEmpty()) {
                etHost.setError("请输入 IP 地址");
                return;
            }
            int port;
            try {
                port = Integer.parseInt(portStr);
                if (port < 1 || port > 65535) {
                    throw new NumberFormatException();
                }
            } catch (NumberFormatException e) {
                etPort.setError("端口范围 1–65535");
                return;
            }

            currentHost = host;
            currentPort = port;
            prefs.edit().putString(KEY_HOST, host).putInt(KEY_PORT, port).apply();
            updateEndpointText();
            dialog.dismiss();
            tcpClient.connect(currentHost, currentPort);
        });

        dialog.show();
    }

    private void showServoCalibrationSheet() {
        BottomSheetDialog dialog = new BottomSheetDialog(this);
        View sheet = LayoutInflater.from(this).inflate(R.layout.sheet_servo_calibration, null);
        dialog.setContentView(sheet);

        LinearLayout container = sheet.findViewById(R.id.servoSliderContainer);
        Slider[] sliders = new Slider[8];
        TextView[] valueTexts = new TextView[8];
        LayoutInflater inflater = LayoutInflater.from(this);

        for (int i = 0; i < 8; i++) {
            final int servoIndex = i;
            View row = inflater.inflate(R.layout.item_servo_slider, container, false);
            TextView tvLabel = row.findViewById(R.id.tvServoLabel);
            TextView tvValue = row.findViewById(R.id.tvServoValue);
            Slider slider = row.findViewById(R.id.sliderServo);

            tvLabel.setText(SERVO_LABELS[i]);
            slider.setValue(lastServoAngles[i]);
            tvValue.setText(lastServoAngles[i] + "°");

            sliders[i] = slider;
            valueTexts[i] = tvValue;

            slider.addOnChangeListener((s, value, fromUser) -> {
                int angle = Math.round(value);
                lastServoAngles[servoIndex] = angle;
                tvValue.setText(angle + "°");
                if (fromUser && tcpClient.isConnected()) {
                    long now = SystemClock.uptimeMillis();
                    if (now - lastServoSendMs[servoIndex] >= SLIDER_THROTTLE_MS) {
                        lastServoSendMs[servoIndex] = now;
                        tcpClient.sendServoAngle(servoIndex, angle);
                        tvActiveBadge.setText("单控微调");
                        tvActiveBadge.setTextColor(ContextCompat.getColor(this, R.color.cat_motion_accent));
                    }
                }
            });

            slider.addOnSliderTouchListener(new Slider.OnSliderTouchListener() {
                @Override
                public void onStartTrackingTouch(@NonNull Slider s) {
                }

                @Override
                public void onStopTrackingTouch(@NonNull Slider s) {
                    int angle = Math.round(s.getValue());
                    lastServoAngles[servoIndex] = angle;
                    if (tcpClient.isConnected()) {
                        tcpClient.sendServoAngle(servoIndex, angle);
                        tvFeedback.setText("舵机 " + servoIndex + " → " + angle + "°");
                    } else {
                        tvFeedback.setText("请先点击右上角连接");
                    }
                }
            });

            container.addView(row);
        }

        sheet.findViewById(R.id.btnSheetStandby).setOnClickListener(v -> {
            v.performHapticFeedback(HapticFeedbackConstants.VIRTUAL_KEY);
            for (int i = 0; i < 8; i++) {
                lastServoAngles[i] = STANDBY_ANGLES[i];
                sliders[i].setValue(STANDBY_ANGLES[i]);
                valueTexts[i].setText(STANDBY_ANGLES[i] + "°");
            }
            if (tcpClient.isConnected()) {
                tcpClient.sendAction('g');
                tvActiveBadge.setText("待机中");
                tvActiveBadge.setTextColor(ContextCompat.getColor(this, R.color.cat_motion_accent));
                tvFeedback.setText("已切回全部待机");
            }
        });

        sheet.findViewById(R.id.btnSheetZero).setOnClickListener(v -> {
            v.performHapticFeedback(HapticFeedbackConstants.VIRTUAL_KEY);
            for (int i = 0; i < 8; i++) {
                lastServoAngles[i] = ZERO_ANGLES[i];
                sliders[i].setValue(ZERO_ANGLES[i]);
                valueTexts[i].setText(ZERO_ANGLES[i] + "°");
            }
            if (tcpClient.isConnected()) {
                tcpClient.sendAction('p');
                tvActiveBadge.setText("零位校准");
                tvActiveBadge.setTextColor(ContextCompat.getColor(this, R.color.cat_pose_accent));
                tvFeedback.setText("已切至全部零位");
            }
        });

        dialog.show();
    }

    private int dpToPx(float dp) {
        return Math.round(dp * getResources().getDisplayMetrics().density);
    }
}
