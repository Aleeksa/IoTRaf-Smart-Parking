package com.example.iotrafparking.service;

import com.example.iotrafparking.dto.*;
import com.example.iotrafparking.entity.ParkingEvent;
import com.example.iotrafparking.entity.ParkingStatus;
import com.example.iotrafparking.repository.ParkingEventRepository;
import com.example.iotrafparking.repository.ParkingStatusRepository;
import org.springframework.http.HttpStatus;
import org.springframework.stereotype.Service;
import org.springframework.transaction.annotation.Transactional;
import org.springframework.web.server.ResponseStatusException;

import java.time.Duration;
import java.time.Instant;
import java.util.List;
import java.util.Set;

@Service
public class ParkingService {
    private static final Set<String> VALID_STATES = Set.of("SLOBODNO", "ULAZI", "ZAUZETO", "IZLAZI");
    private final ParkingStatusRepository statusRepository;
    private final ParkingEventRepository eventRepository;

    public ParkingService(ParkingStatusRepository statusRepository, ParkingEventRepository eventRepository) {
        this.statusRepository = statusRepository;
        this.eventRepository = eventRepository;
    }

    @Transactional
    public ParkingStatusResponse updateStatus(ParkingStatusRequest request) {
        String state = request.state().trim().toUpperCase();
        if (!VALID_STATES.contains(state)) {
            throw new ResponseStatusException(HttpStatus.BAD_REQUEST, "Nepoznato stanje parkinga: " + state);
        }
        if (request.distanceCm() < 0 || request.currentCostRsd() < 0 || request.lastSessionCostRsd() < 0) {
            throw new ResponseStatusException(HttpStatus.BAD_REQUEST, "Vrednosti ne mogu biti negativne");
        }

        Instant now = Instant.now();
        ParkingStatus status = statusRepository.findByDeviceId(request.deviceId().trim()).orElse(null);
        boolean isNew = status == null;
        String oldState = isNew ? null : status.getState();
        boolean oldGateOpen = !isNew && status.isGateOpen();

        if (isNew) {
            status = new ParkingStatus();
            status.setDeviceId(request.deviceId().trim());
        }

        status.setState(state);
        status.setIrDetected(request.irDetected());
        status.setDistanceCm(request.distanceCm());
        status.setGateOpen(request.gateOpen());
        status.setCurrentCostRsd(request.currentCostRsd());
        status.setCurrentSessionSeconds(request.currentSessionSeconds());
        status.setLastSessionSeconds(request.lastSessionSeconds());
        status.setLastSessionCostRsd(request.lastSessionCostRsd());
        status.setPricePerIntervalRsd(request.pricePerIntervalRsd());
        status.setUptimeSeconds(request.uptimeSeconds());
        status.setLastReportedAt(now);
        status.setUpdatedAt(now);
        statusRepository.save(status);

        if (isNew) {
            addEvent(status, "DEVICE_ONLINE", "Uređaj se javio backendu.", now);
        } else if (!oldState.equals(state)) {
            addEvent(status, "STATE_CHANGED", "Promena stanja: " + oldState + " → " + state + ".", now);
        }

        if (!isNew && oldGateOpen != request.gateOpen()) {
            addEvent(status, request.gateOpen() ? "GATE_OPENED" : "GATE_CLOSED",
                    request.gateOpen() ? "Rampa je otvorena." : "Rampa je zatvorena.", now);
        }

        if (!isNew && "ZAUZETO".equals(oldState) && "IZLAZI".equals(state)) {
            ParkingEvent sessionEvent = new ParkingEvent();
            sessionEvent.setDeviceId(status.getDeviceId());
            sessionEvent.setEventType("SESSION_FINISHED");
            sessionEvent.setState(status.getState());
            sessionEvent.setDescription("Vozilo je napustilo parking. Naplata: "
                    + status.getLastSessionCostRsd() + " RSD.");
            sessionEvent.setGateOpen(status.isGateOpen());
            sessionEvent.setIrDetected(status.isIrDetected());
            sessionEvent.setDistanceCm(status.getDistanceCm());
            sessionEvent.setCostRsd(status.getLastSessionCostRsd());
            sessionEvent.setSessionSeconds(status.getLastSessionSeconds());
            sessionEvent.setCreatedAt(now);
            eventRepository.save(sessionEvent);
        }

        return toResponse(status, now);
    }

    @Transactional(readOnly = true)
    public List<ParkingStatusResponse> getStatuses() {
        Instant now = Instant.now();
        return statusRepository.findAllByOrderByDeviceIdAsc().stream()
                .map(status -> toResponse(status, now)).toList();
    }

    @Transactional(readOnly = true)
    public ParkingStatusResponse getStatus(String deviceId) {
        ParkingStatus status = statusRepository.findByDeviceId(deviceId)
                .orElseThrow(() -> new ResponseStatusException(HttpStatus.NOT_FOUND, "Parking uređaj nije pronađen"));
        return toResponse(status, Instant.now());
    }

    @Transactional(readOnly = true)
    public List<ParkingEventResponse> getEvents(String deviceId) {
        List<ParkingEvent> events = (deviceId == null || deviceId.isBlank())
                ? eventRepository.findTop100ByOrderByCreatedAtDesc()
                : eventRepository.findTop100ByDeviceIdOrderByCreatedAtDesc(deviceId);
        return events.stream().map(this::toEventResponse).toList();
    }

    @Transactional(readOnly = true)
    public ParkingSummaryResponse getSummary() {
        Instant now = Instant.now();
        List<ParkingStatus> statuses = statusRepository.findAll();
        long occupied = statuses.stream().filter(s -> "ZAUZETO".equals(s.getState())).count();
        long free = statuses.stream().filter(s -> "SLOBODNO".equals(s.getState())).count();
        long online = statuses.stream().filter(s -> isOnline(s, now)).count();
        long gatesOpen = statuses.stream().filter(ParkingStatus::isGateOpen).count();
        return new ParkingSummaryResponse(statuses.size(), occupied, free, online, gatesOpen);
    }

    @Transactional
    public void reset() {
        eventRepository.deleteAllInBatch();
        statusRepository.deleteAllInBatch();
    }

    private void addEvent(ParkingStatus status, String type, String description, Instant now) {
        ParkingEvent event = new ParkingEvent();
        event.setDeviceId(status.getDeviceId());
        event.setEventType(type);
        event.setState(status.getState());
        event.setDescription(description);
        event.setGateOpen(status.isGateOpen());
        event.setIrDetected(status.isIrDetected());
        event.setDistanceCm(status.getDistanceCm());
        event.setCostRsd(status.getCurrentCostRsd());
        event.setSessionSeconds(status.getCurrentSessionSeconds());
        event.setCreatedAt(now);
        eventRepository.save(event);
    }

    private ParkingStatusResponse toResponse(ParkingStatus s, Instant now) {
        return new ParkingStatusResponse(s.getDeviceId(), s.getState(), s.isIrDetected(), s.getDistanceCm(),
                s.isGateOpen(), s.getCurrentCostRsd(), s.getCurrentSessionSeconds(), s.getLastSessionSeconds(),
                s.getLastSessionCostRsd(), s.getPricePerIntervalRsd(), s.getUptimeSeconds(), isOnline(s, now),
                s.getLastReportedAt(), s.getUpdatedAt());
    }

    private boolean isOnline(ParkingStatus s, Instant now) {
        return s.getLastReportedAt() != null && Duration.between(s.getLastReportedAt(), now).getSeconds() <= 8;
    }

    private ParkingEventResponse toEventResponse(ParkingEvent e) {
        return new ParkingEventResponse(e.getId(), e.getDeviceId(), e.getEventType(), e.getState(),
                e.getDescription(), e.isGateOpen(), e.isIrDetected(), e.getDistanceCm(), e.getCostRsd(),
                e.getSessionSeconds(), e.getCreatedAt());
    }
}
