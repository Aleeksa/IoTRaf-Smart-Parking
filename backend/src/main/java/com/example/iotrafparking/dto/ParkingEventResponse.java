package com.example.iotrafparking.dto;

import java.time.Instant;

public record ParkingEventResponse(
    Long id,
    String deviceId,
    String eventType,
    String state,
    String description,
    boolean gateOpen,
    boolean irDetected,
    double distanceCm,
    int costRsd,
    long sessionSeconds,
    Instant createdAt
) {}
