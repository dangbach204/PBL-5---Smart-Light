package com.espressif;

import android.content.Context;
import android.net.ConnectivityManager;
import android.net.Network;
import android.net.NetworkCapabilities;
import android.net.DhcpInfo;
import android.net.wifi.WifiManager;

import com.espressif.ui.models.EspNode;

import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.nio.charset.StandardCharsets;

/** Accesses the firmware web API over the phone's Wi-Fi connection. */
public class SmartLightWebClient {
    private final Context context;
    private final String nodeId;

    public SmartLightWebClient(Context context, String nodeId) {
        this.context = context.getApplicationContext();
        this.nodeId = nodeId;
    }

    private Network wifiNetwork() throws IOException {
        ConnectivityManager manager = (ConnectivityManager) context.getSystemService(Context.CONNECTIVITY_SERVICE);
        if (manager != null) {
            for (Network network : manager.getAllNetworks()) {
                NetworkCapabilities caps = manager.getNetworkCapabilities(network);
                if (caps != null && caps.hasTransport(NetworkCapabilities.TRANSPORT_WIFI)) return network;
            }
        }
        throw new IOException("Điện thoại chưa kết nối Wi-Fi");
    }

    private String host() throws IOException {
        EspApplication app = (EspApplication) context;
        EspNode node = app.nodeMap.get(nodeId);
        if (node != null && node.getIpAddress() != null && !node.getIpAddress().isEmpty())
            return node.getIpAddress();
        WifiManager wifi = (WifiManager) context.getApplicationContext().getSystemService(Context.WIFI_SERVICE);
        DhcpInfo dhcp = wifi == null ? null : wifi.getDhcpInfo();
        if (dhcp != null && dhcp.gateway == 0x0104A8C0) return "192.168.4.1";
        throw new IOException("Hãy kết nối cùng Wi-Fi với đèn");
    }

    private String request(String path, String body) throws IOException {
        HttpURLConnection connection = (HttpURLConnection) wifiNetwork()
                .openConnection(new URL("http://" + host() + path));
        connection.setConnectTimeout(4000);
        connection.setReadTimeout(7000);
        connection.setUseCaches(false);
        try {
            if (body != null) {
                connection.setRequestMethod("POST");
                connection.setDoOutput(true);
                connection.setRequestProperty("Content-Type", "application/x-www-form-urlencoded; charset=UTF-8");
                byte[] bytes = body.getBytes(StandardCharsets.US_ASCII);
                connection.setFixedLengthStreamingMode(bytes.length);
                try (OutputStream output = connection.getOutputStream()) { output.write(bytes); }
            }
            if (connection.getResponseCode() != 200) throw new IOException("HTTP " + connection.getResponseCode());
            try (InputStream input = connection.getInputStream()) {
                byte[] buffer = new byte[4096];
                int count;
                java.io.ByteArrayOutputStream output = new java.io.ByteArrayOutputStream();
                while ((count = input.read(buffer)) != -1) output.write(buffer, 0, count);
                return output.toString("UTF-8");
            }
        } finally {
            connection.disconnect();
        }
    }

    public String loadPaint() throws IOException {
        String result = request("/paint", null);
        if (result.length() != 32 * 15 * 6) throw new IOException("Dữ liệu bảng vẽ không hợp lệ");
        return result;
    }

    public void savePaint(String hex) throws IOException {
        if (hex == null || hex.length() != 32 * 15 * 6) throw new IOException("Dữ liệu bảng vẽ không hợp lệ");
        request("/paint", "d=" + hex);
    }

    public void saveImage(String hex) throws IOException {
        if (hex == null || hex.length() != 32 * 15 * 6) throw new IOException("Dữ liệu ảnh không hợp lệ");
        request("/img", "d=" + hex);
    }

    public void syncTime() throws IOException {
        request("/time?t=" + System.currentTimeMillis() / 1000L, null);
    }
}
