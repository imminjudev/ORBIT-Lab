package com.orbitlab.backend.model.entity;

import jakarta.persistence.*;

import java.time.LocalDateTime;
import java.time.ZoneOffset;

@Entity
@Table(name = "astronomical_targets")
public class AstronomicalTarget {

    @Id
    @Column(name = "target_id", length = 64)
    private String targetId;

    @Column(nullable = false, length = 150)
    private String name;

    @Column(name = "target_type", length = 64)
    private String targetType;

    @Column(name = "right_ascension_deg", nullable = false)
    private double rightAscensionDeg;

    @Column(name = "declination_deg", nullable = false)
    private double declinationDeg;

    @Column(name = "apparent_magnitude")
    private Double apparentMagnitude;

    @Column(name = "created_at", nullable = false)
    private LocalDateTime createdAt;

    protected AstronomicalTarget() {
    }

    public AstronomicalTarget(
            String targetId,
            String name,
            String targetType,
            double rightAscensionDeg,
            double declinationDeg,
            Double apparentMagnitude
    ) {
        this.targetId = targetId;
        this.name = name;
        this.targetType = targetType;
        this.rightAscensionDeg = rightAscensionDeg;
        this.declinationDeg = declinationDeg;
        this.apparentMagnitude = apparentMagnitude;
        this.createdAt = LocalDateTime.now(ZoneOffset.UTC);
    }

    public String getTargetId() {
        return targetId;
    }

    public String getName() {
        return name;
    }

    public String getTargetType() {
        return targetType;
    }

    public double getRightAscensionDeg() {
        return rightAscensionDeg;
    }

    public double getDeclinationDeg() {
        return declinationDeg;
    }

    public Double getApparentMagnitude() {
        return apparentMagnitude;
    }

    public LocalDateTime getCreatedAt() {
        return createdAt;
    }
}