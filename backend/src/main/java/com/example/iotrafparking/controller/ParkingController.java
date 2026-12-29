package com.example.iotrafparking.controller;

import com.example.iotrafparking.dto.*;
import com.example.iotrafparking.service.ParkingService;
import org.springframework.web.bind.annotation.*;
import java.util.List;
import java.util.Map;

@RestController
@RequestMapping("/api/parking")
public class ParkingController {
    private final ParkingService parkingService;

    public ParkingController(ParkingService parkingService) {
        this.parkingService = parkingService;
    }

    @GetMapping("/status")
    public List<ParkingStatusResponse> status() {
        return parkingService.getStatuses();
    }

    @GetMapping("/status/{deviceId}")
    public ParkingStatusResponse status(@PathVariable String deviceId) {
        return parkingService.getStatus(deviceId);
    }

    @GetMapping("/events")
    public List<ParkingEventResponse> events(@RequestParam(required = false) String deviceId) {
        return parkingService.getEvents(deviceId);
    }

    @GetMapping("/summary")
    public ParkingSummaryResponse summary() {
        return parkingService.getSummary();
    }

    // Koristi samo lokalno tokom testiranja/prezentacije.
    @DeleteMapping("/reset")
    public Map<String, String> reset() {
        parkingService.reset();
        return Map.of("status", "OK", "message", "Parking evidencija je obrisana");
    }
}
