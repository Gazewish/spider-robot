package com.spider.controller;

import android.content.Context;
import android.net.ConnectivityManager;
import android.net.Network;
import android.net.NetworkCapabilities;
import android.os.Handler;
import android.os.Looper;

import java.io.IOException;
import java.io.OutputStream;
import java.net.InetSocketAddress;
import java.net.Socket;
import java.nio.charset.StandardCharsets;
import java.util.Locale;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/**
 * 轻量级非阻塞 TCP 客户端：专用于连接 ESP8266 热点 (默认 192.168.1.101:8266)。
 * 优先绑定到当前 WiFi 网络，避免无外网热点下手机流量抢占路由导致连接失败。
 */
public final class SpiderTcpClient {

    public enum State {
        DISCONNECTED,
        CONNECTING,
        CONNECTED,
        ERROR
    }

    public interface Listener {
        void onStateChanged(State state, String message);
    }

    private static final int CONNECT_TIMEOUT_MS = 3000;

    private final Context appContext;
    private final Listener listener;
    private final Handler mainHandler = new Handler(Looper.getMainLooper());
    private final ExecutorService executor = Executors.newSingleThreadExecutor();

    private volatile State currentState = State.DISCONNECTED;
    private Socket socket;
    private OutputStream outputStream;

    public SpiderTcpClient(Context context, Listener listener) {
        this.appContext = context.getApplicationContext();
        this.listener = listener;
    }

    public State getState() {
        return currentState;
    }

    public boolean isConnected() {
        return currentState == State.CONNECTED;
    }

    public void connect(final String host, final int port) {
        executor.execute(() -> {
            closeQuietly();
            notifyState(State.CONNECTING, "正在连接 " + host + ":" + port + " …");
            try {
                Socket newSocket = createWifiPreferredSocket();
                newSocket.setTcpNoDelay(true);
                newSocket.connect(new InetSocketAddress(host, port), CONNECT_TIMEOUT_MS);
                socket = newSocket;
                outputStream = newSocket.getOutputStream();
                notifyState(State.CONNECTED, "已连接至 " + host + ":" + port);
            } catch (IOException e) {
                closeQuietly();
                notifyState(State.ERROR, "连接失败：请确认手机已连上蜘蛛 WiFi");
            }
        });
    }

    public void disconnect() {
        executor.execute(() -> {
            closeQuietly();
            notifyState(State.DISCONNECTED, "已断开连接");
        });
    }

    public void sendAction(final char cmd) {
        sendRaw(String.valueOf(cmd));
    }

    public void sendServoAngle(final int servoIndex, final int angle) {
        sendRaw(formatServoCommand(servoIndex, angle));
    }

    public static String formatServoCommand(int servoIndex, int angle) {
        int clampedIndex = Math.max(0, Math.min(7, servoIndex));
        int clampedAngle = Math.max(0, Math.min(180, angle));
        char prefix = (char) ('s' + clampedIndex);
        return String.format(Locale.US, "%c%03d", prefix, clampedAngle);
    }

    private void sendRaw(final String payload) {
        executor.execute(() -> {
            if (outputStream == null || socket == null || socket.isClosed() || !socket.isConnected()) {
                notifyState(State.DISCONNECTED, "尚未连接，请先点击右上角连接");
                return;
            }
            try {
                outputStream.write(payload.getBytes(StandardCharsets.US_ASCII));
                outputStream.flush();
            } catch (IOException e) {
                closeQuietly();
                notifyState(State.ERROR, "连接已中断，请重新连接");
            }
        });
    }

    public void shutdown() {
        executor.execute(this::closeQuietly);
        executor.shutdown();
    }

    private Socket createWifiPreferredSocket() throws IOException {
        ConnectivityManager cm = (ConnectivityManager) appContext.getSystemService(Context.CONNECTIVITY_SERVICE);
        if (cm != null) {
            Network[] networks = cm.getAllNetworks();
            for (Network network : networks) {
                NetworkCapabilities caps = cm.getNetworkCapabilities(network);
                if (caps != null && caps.hasTransport(NetworkCapabilities.TRANSPORT_WIFI)) {
                    try {
                        return network.getSocketFactory().createSocket();
                    } catch (IOException ignored) {
                        // 回退到默认 Socket
                    }
                }
            }
        }
        return new Socket();
    }

    private void closeQuietly() {
        if (outputStream != null) {
            try {
                outputStream.close();
            } catch (IOException ignored) {
            }
            outputStream = null;
        }
        if (socket != null) {
            try {
                socket.close();
            } catch (IOException ignored) {
            }
            socket = null;
        }
    }

    private void notifyState(final State state, final String message) {
        currentState = state;
        mainHandler.post(() -> {
            if (listener != null) {
                listener.onStateChanged(state, message);
            }
        });
    }
}
