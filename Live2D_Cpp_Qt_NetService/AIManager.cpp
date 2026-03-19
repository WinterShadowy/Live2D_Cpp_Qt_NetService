#include "AIManager.h"


AIManager& AIManager::instance()
{
	static AIManager ins;
	return ins;
}

void AIManager::InitAIManager(const QString qstr_url, const QString qstr_apiKey)
{
	if (qstr_url.isEmpty() || qstr_apiKey.isEmpty())
	{
		return;
	}
	this->m_url = qstr_url.toStdString();
	this->m_api_key = qstr_apiKey.toStdString();
	this->m_ai->InitAI(this->m_url, this->m_api_key);
	return;
}

bool AIManager::InitAIManager(const std::string& str_url, const std::string& str_apiKey)
{
	if (str_url.empty() || str_apiKey.empty())
	{
		return false;
	}
	this->m_url = str_url;
	this->m_api_key = str_apiKey;
	this->m_ai->InitAI(str_url, str_apiKey);
	return true;
}

void AIManager::ReInitAIManager(const QString qstr_url, const QString qstr_apiKey)
{
	this->m_url = qstr_url.toStdString();
	this->m_api_key = qstr_apiKey.toStdString();
	this->m_ai->Reinitialize(this->m_url, this->m_api_key);
	return;
}

void AIManager::ReInitAIManager(const std::string& str_url, const std::string& str_apiKey)
{
	this->m_url = str_url;
	this->m_api_key = str_apiKey;
	this->m_ai->Reinitialize(this->m_url, this->m_api_key);
	return;
}

void AIManager::SetURL(const QString& qstr_url)
{
	this->m_url = qstr_url.toStdString();
	return;
}

void AIManager::ResetURL(const QString& qstr_url)
{
	this->m_url = qstr_url.toStdString();
	this->m_ai->Reinitialize(this->m_url, this->m_api_key);
	return;
}

void AIManager::SetAPIKey(const QString& qstr_apiKey)
{
	this->m_api_key = qstr_apiKey.toStdString();
	return;
}

void AIManager::ResetAPIKey(const QString& qstr_apiKey)
{
	this->m_api_key = qstr_apiKey.toStdString();
	this->m_ai->Reinitialize(this->m_url, this->m_api_key);
}

std::string AIManager::GetAIReply(const nlohmann::json& req)
{
	m_ai->SendRequest(req, AI_CHAT);
	return m_ai->Set_Chat()->GetReply().GetContent().Reply<std::string>();
}

AIManager::AIManager()
{
	m_ai = std::make_unique<ALL_AI::AI>();
}

AIManager::~AIManager()
{
}
