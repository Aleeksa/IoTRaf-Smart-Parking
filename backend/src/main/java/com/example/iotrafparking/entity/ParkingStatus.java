package com.example.iotrafparking.entity;

import jakarta.persistence.*;
import java.time.Instant;

@Entity
@Table(name = "parking_status")
public class ParkingStatus {
    @Id @GeneratedValue(strategy = GenerationType.IDENTITY)
    private Long id;
    @Column(nullable = false, unique = true, length = 80)
    private String deviceId;
    @Column(nullable = false, length = 24)
    private String state;
    private boolean irDetected;
    private double distanceCm;
    private boolean gateOpen;
    private int currentCostRsd;
    private long currentSessionSeconds;
    private long lastSessionSeconds;
    private int lastSessionCostRsd;
    private int pricePerIntervalRsd;
    private long uptimeSeconds;
    private Instant lastReportedAt;
    private Instant updatedAt;

    public Long getId() { return id; }
    public String getDeviceId() { return deviceId; }
    public void setDeviceId(String deviceId) { this.deviceId = deviceId; }
    public String getState() { return state; }
    public void setState(String state) { this.state = state; }
    public boolean isIrDetected() { return irDetected; }
    public void setIrDetected(boolean irDetected) { this.irDetected = irDetected; }
    public double getDistanceCm() { return distanceCm; }
    public void setDistanceCm(double distanceCm) { this.distanceCm = distanceCm; }
    public boolean isGateOpen() { return gateOpen; }
    public void setGateOpen(boolean gateOpen) { this.gateOpen = gateOpen; }
    public int getCurrentCostRsd() { return currentCostRsd; }
    public void setCurrentCostRsd(int currentCostRsd) { this.currentCostRsd = currentCostRsd; }
    public long getCurrentSessionSeconds() { return currentSessionSeconds; }
    public void setCurrentSessionSeconds(long value) { this.currentSessionSeconds = value; }
    public long getLastSessionSeconds() { return lastSessionSeconds; }
    public void setLastSessionSeconds(long value) { this.lastSessionSeconds = value; }
    public int getLastSessionCostRsd() { return lastSessionCostRsd; }
    public void setLastSessionCostRsd(int value) { this.lastSessionCostRsd = value; }
    public int getPricePerIntervalRsd() { return pricePerIntervalRsd; }
    public void setPricePerIntervalRsd(int value) { this.pricePerIntervalRsd = value; }
    public long getUptimeSeconds() { return uptimeSeconds; }
    public void setUptimeSeconds(long value) { this.uptimeSeconds = value; }
    public Instant getLastReportedAt() { return lastReportedAt; }
    public void setLastReportedAt(Instant value) { this.lastReportedAt = value; }
    public Instant getUpdatedAt() { return updatedAt; }
    public void setUpdatedAt(Instant value) { this.updatedAt = value; }
}
