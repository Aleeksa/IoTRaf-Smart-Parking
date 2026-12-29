package com.example.iotrafparking.dto;

import java.time.Instant;

public record ParkingStatusResponse(
    String deviceId,
    String state,
    boolean irDetected,
    double distanceCm,
    boolean gateOpen,
    int currentCostRsd,
    long currentSessionSeconds,
    long lastSessionSeconds,
    int lastSessionCostRsd,
    int pricePerIntervalRsd,
    long uptimeSeconds,
    boolean online,
    Instant lastReportedAt,
    Instant updatedAt
) {}
