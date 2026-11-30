package com.orbitlab.backend.model.entity;

import jakarta.persistence.*;

import java.time.LocalDateTime;
import java.time.ZoneOffset;

@Entity
@Table(name = "observation_stations")
public class ObservationStation {

    @Id
    @GeneratedValue(strategy = GenerationType.IDENTITY)
    private Long id;

    @Column(nullable = false, length = 150)
    private String name;

    @Column(name = "latitude_deg", nullable = false)
    private double latitudeDeg;

    @Column(name = "longitude_deg", nullable = false)
    private double longitudeDeg;

    @Column(name = "altitude_km", nullable = false)
    private double altitudeKm;

    @Column(name = "created_at", nullable = false)
    private LocalDateTime createdAt;

    protected ObservationStation() {
    }

    public ObservationStation(
            String name,
            double latitudeDeg,
            double longitudeDeg,
            double altitudeKm
    ) {
        this.name = name;
        this.latitudeDeg = latitudeDeg;
        this.longitudeDeg = longitudeDeg;
        this.altitudeKm = altitudeKm;
        this.createdAt = LocalDateTime.now(ZoneOffset.UTC);
    }

    public Long getId() {
        return id;
    }

    public String getName() {
        return name;
    }

    public double getLatitudeDeg() {
        return latitudeDeg;
    }

    public double getLongitudeDeg() {
        return longitudeDeg;
    }

    public double getAltitudeKm() {
        return altitudeKm;
    }

    public LocalDateTime getCreatedAt() {
        return createdAt;
    }
}