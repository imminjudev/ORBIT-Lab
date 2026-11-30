package com.orbitlab.backend.service;

import com.orbitlab.backend.dto.response.SystemInfoResponse;

public interface SystemService {

    SystemInfoResponse getSystemInfo();
}