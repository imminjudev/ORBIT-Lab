package com.orbitlab.backend.model.entity;

import jakarta.persistence.*;
import java.time.LocalDateTime;
import java.time.ZoneOffset;

@Entity
@Table(name = "satellites")
public class Satellite {

    @Id
    @Column(name = "norad_id")
    private Long noradId;

    @Column(nullable = false, length = 150)
    private String name;

    @Column(name = "international_designator", length = 32)
    private String internationalDesignator;

    @Column(name = "created_at", nullable = false)
    private LocalDateTime createdAt;

    protected Satellite() {
    }

    public Satellite(
            Long noradId,
            String name,
            String internationalDesignator
    ) {
        this.noradId = noradId;
        this.name = name;
        this.internationalDesignator = internationalDesignator;
        this.createdAt = LocalDateTime.now(ZoneOffset.UTC);
    }

    public Long getNoradId() {
        return noradId;
    }

    public String getName() {
        return name;
    }

    public String getInternationalDesignator() {
        return internationalDesignator;
    }

    public LocalDateTime getCreatedAt() {
        return createdAt;
    }

    public void setName(String name) {
        this.name = name;
    }

    public void setInternationalDesignator(String value) {
        this.internationalDesignator = value;
    }
}