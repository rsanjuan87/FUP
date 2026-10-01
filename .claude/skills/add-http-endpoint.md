# Skill: Add New HTTP Endpoint

## Trigger
When adding a new HTTP endpoint to the desktop server or Android client.

## Workflow

### 1. Define JSON Contract
Document the endpoint in `docs/api-contract.md`:
- Method (GET/POST)
- Path
- Request/Response JSON schema
- Direction (Android → Desktop or Desktop → Android)

### 2. Implement Desktop Server Endpoint
File: `app/server.h` / `app/server.cpp`

```cpp
// In server.h — add handler declaration
void handleNewEndpoint(QTcpSocket *socket, const QJsonObject &data);

// In server.cpp — add route in the request parser
// Parse incoming request and route to handler
```

### 3. Implement Android Client Call
File: `server/app/src/main/java/org/santech/fup/FeedBack.kt`

```kotlin
// Add Retrofit interface method
@POST("new_endpoint")
suspend fun sendNewData(@Body data: NewDataModel): Response<NewResponse>

// Add data class
data class NewDataModel(
    @Field("field1") val field1: String,
    @Field("field2") val field2: String
)
```

### 4. Test
- Build desktop: `cd app && qmake fup.pro && make`
- Build Android: `cd server && ./gradlew assembleDebug`
- Test with curl: `curl -X POST http://localhost:44333/new_endpoint -d '{"field1":"test"}'`
- Verify Android app sends data correctly

## Checklist
- [ ] JSON contract documented
- [ ] Desktop endpoint implemented
- [ ] Android client method added
- [ ] Tested with curl
- [ ] Tested with Android app
- [ ] Error handling in place
