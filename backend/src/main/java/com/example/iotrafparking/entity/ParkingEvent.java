package com.example.iotrafparking.entity;

import jakarta.persistence.*;
import java.time.Instant;

@Entity
@Table(name = "parking_events")
public class ParkingEvent {
    @Id @GeneratedValue(strategy = GenerationType.IDENTITY)
    private Long id;
    @Column(nullable = false, length = 80)
    private String deviceId;
    @Column(nullable = false, length = 40)
    private String eventType;
    @Column(nullable = false, length = 24)
    private String state;
    @Column(nullable = false, length = 240)
    private String description;
    private boolean gateOpen;
    private boolean irDetected;
    private double distanceCm;
    private int costRsd;
    private long sessionSeconds;
    @Column(nullable = false)
    private Instant createdAt;

    public Long getId() { return id; }
    public String getDeviceId() { return deviceId; }
    public void setDeviceId(String value) { this.deviceId = value; }
    public String getEventType() { return eventType; }
    public void setEventType(String value) { this.eventType = value; }
    public String getState() { return state; }
    public void setState(String value) { this.state = value; }
    public String getDescription() { return description; }
    public void setDescription(String value) { this.description = value; }
    public boolean isGateOpen() { return gateOpen; }
    public void setGateOpen(boolean value) { this.gateOpen = value; }
    public boolean isIrDetected() { return irDetected; }
    public void setIrDetected(boolean value) { this.irDetected = value; }
    public double getDistanceCm() { return distanceCm; }
    public void setDistanceCm(double value) { this.distanceCm = value; }
    public int getCostRsd() { return costRsd; }
    public void setCostRsd(int value) { this.costRsd = value; }
    public long getSessionSeconds() { return sessionSeconds; }
    public void setSessionSeconds(long value) { this.sessionSeconds = value; }
    public Instant getCreatedAt() { return createdAt; }
    public void setCreatedAt(Instant value) { this.createdAt = value; }
}
