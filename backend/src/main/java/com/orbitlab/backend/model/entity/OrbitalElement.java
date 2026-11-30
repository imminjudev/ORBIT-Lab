package com.orbitlab.backend.model.entity;

import com.orbitlab.backend.model.enums.OrbitFormat;

import jakarta.persistence.*;

import java.time.LocalDateTime;
import java.time.ZoneOffset;

@Entity
@Table(name = "orbital_elements")
public class OrbitalElement {

    @Id
    @GeneratedValue(strategy = GenerationType.IDENTITY)
    private Long id;

    @ManyToOne(fetch = FetchType.LAZY, optional = false)
    @JoinColumn(name = "norad_id", nullable = false)
    private Satellite satellite;

    @Enumerated(EnumType.STRING)
    @Column(name = "orbit_format", nullable = false)
    private OrbitFormat orbitFormat;

    @Column(name = "epoch_utc", nullable = false)
    private LocalDateTime epochUtc;

    @Column(name = "inclination_deg", nullable = false)
    private double inclinationDeg;

    @Column(nullable = false)
    private double eccentricity;

    @Column(name = "raan_deg", nullable = false)
    private double raanDeg;

    @Column(name = "argument_of_perigee_deg", nullable = false)
    private double argumentOfPerigeeDeg;

    @Column(name = "mean_anomaly_deg", nullable = false)
    private double meanAnomalyDeg;

    @Column(name = "mean_motion_rev_per_day", nullable = false)
    private double meanMotionRevPerDay;

    private Double bstar;

    @Column(name = "source_name", length = 255)
    private String sourceName;

    @Column(
            name = "raw_data",
            nullable = false,
            columnDefinition = "LONGTEXT"
    )
    private String rawData;

    @Column(name = "created_at", nullable = false)
    private LocalDateTime createdAt;

    protected OrbitalElement() {
    }

    public OrbitalElement(
            Satellite satellite,
            OrbitFormat orbitFormat,
            LocalDateTime epochUtc,
            double inclinationDeg,
            double eccentricity,
            double raanDeg,
            double argumentOfPerigeeDeg,
            double meanAnomalyDeg,
            double meanMotionRevPerDay,
            Double bstar,
            String sourceName,
            String rawData
    ) {
        this.satellite = satellite;
        this.orbitFormat = orbitFormat;
        this.epochUtc = epochUtc;
        this.inclinationDeg = inclinationDeg;
        this.eccentricity = eccentricity;
        this.raanDeg = raanDeg;
        this.argumentOfPerigeeDeg = argumentOfPerigeeDeg;
        this.meanAnomalyDeg = meanAnomalyDeg;
        this.meanMotionRevPerDay = meanMotionRevPerDay;
        this.bstar = bstar;
        this.sourceName = sourceName;
        this.rawData = rawData;
        this.createdAt = LocalDateTime.now(ZoneOffset.UTC);
    }

    public Long getId() {
        return id;
    }

    public Satellite getSatellite() {
        return satellite;
    }

    public OrbitFormat getOrbitFormat() {
        return orbitFormat;
    }

    public LocalDateTime getEpochUtc() {
        return epochUtc;
    }

    public double getInclinationDeg() {
        return inclinationDeg;
    }

    public double getEccentricity() {
        return eccentricity;
    }

    public double getRaanDeg() {
        return raanDeg;
    }

    public double getArgumentOfPerigeeDeg() {
        return argumentOfPerigeeDeg;
    }

    public double getMeanAnomalyDeg() {
        return meanAnomalyDeg;
    }

    public double getMeanMotionRevPerDay() {
        return meanMotionRevPerDay;
    }

    public Double getBstar() {
        return bstar;
    }

    public String getSourceName() {
        return sourceName;
    }

    public String getRawData() {
        return rawData;
    }

    public LocalDateTime getCreatedAt() {
        return createdAt;
    }
}